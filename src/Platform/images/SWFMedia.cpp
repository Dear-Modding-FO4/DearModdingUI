#include <Platform/images/Animation.h>

#include "GdiSession.h"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string_view>

namespace DearModdingUI::Media
{
	namespace
	{
		using Bytes = std::span<const uint8_t>;
		constexpr size_t budget = 96 * 1024 * 1024;
		void Check(bool ok, const char* reason)
		{
			if (!ok)
				throw std::runtime_error(reason);
		}

		class Reader
		{
		public:
			explicit Reader(Bytes bytes) : data(bytes) {}
			bool Empty() const { return pos == data.size() * 8; }
			uint32_t Bits(unsigned n)
			{
				Check(n <= 32 && n <= data.size() * 8 - pos, "Truncated SWF field");
				uint32_t val{};
				while (n--)
				{
					val = (val << 1) | ((data[pos / 8] >> (7 - pos % 8)) & 1);
					++pos;
				}

				return val;
			}

			int32_t Signed(unsigned n)
			{
				if (!n)
					return 0;
				const auto v = Bits(n), sign = 1u << (n - 1);
				return static_cast<int32_t>((v ^ sign) - sign);
			}

			void Align() { pos = (pos + 7) & ~size_t{7}; }
			Bytes Take(size_t count)
			{
				Align();
				const auto offset = pos / 8;
				Check(count <= data.size() - offset, "Truncated SWF record");
				pos += count * 8;
				return data.subspan(offset, count);
			}

			Bytes Rest()
			{
				Align();
				return Take(data.size() - pos / 8);
			}

			uint8_t U8() { return Take(1)[0]; }
			uint16_t U16()
			{
				auto b = Take(2);
				return uint16_t(b[0] | b[1] << 8);
			}

			uint32_t U32()
			{
				auto lo = U16();
				return lo | uint32_t(U16()) << 16;
			}

		private:
			Bytes data;
			size_t pos{};
		};

		struct Tag
		{
			unsigned type;
			Bytes data;
		};

		Tag Next(Reader& r)
		{
			const auto header = r.U16();
			const auto len = header & 63u;
			return {unsigned(header >> 6), r.Take(len == 63 ? r.U32() : len)};
		}

		struct Rect
		{
			int left, right, top, bottom;
		};

		Rect Bounds(Reader& r)
		{
			auto n = r.Bits(5);
			Rect rect{r.Signed(n), r.Signed(n), r.Signed(n), r.Signed(n)};
			r.Align();
			return rect;
		}

		struct Transform
		{
			float a{1}, b{}, c{}, d{1}, x{}, y{};
			Gdiplus::PointF Point(float px, float py) const
			{
				return {a * px + c * py + x, b * px + d * py + y};
			}
		};

		Transform Matrix(Reader& r)
		{
			Transform m;
			if (r.Bits(1))
			{
				auto n = r.Bits(5);
				m.a = r.Signed(n) / 65536.f;
				m.d = r.Signed(n) / 65536.f;
			}

			if (r.Bits(1))
			{
				auto n = r.Bits(5);
				m.b = r.Signed(n) / 65536.f;
				m.c = r.Signed(n) / 65536.f;
			}

			auto n = r.Bits(5);
			m.x = float(r.Signed(n));
			m.y = float(r.Signed(n));
			r.Align();
			return m;
		}

		std::vector<uint8_t> Inflate(Bytes src, size_t count)
		{
			Check(count && count <= budget && src.size() <= budget,
				"SWF decompression limit exceeded");
			std::vector<uint8_t> out(count);
			uLongf size = static_cast<uLongf>(count);
			Check(
				uncompress(out.data(), &size, src.data(), static_cast<uLong>(src.size())) == Z_OK &&
					size == count,
				"Invalid compressed SWF data");
			return out;
		}

		struct Library
		{
			std::vector<uint8_t> body;
			std::map<unsigned, Tag> definitions;
			std::map<std::string, unsigned, std::less<>> symbols;
			unsigned rate{};

			const Tag& Definition(unsigned id) const
			{
				const auto it = definitions.find(id);
				Check(it != definitions.end(),
					"MovieClip references a missing or unsupported SWF object");
				return it->second;
			}

			explicit Library(const std::filesystem::path& path)
			{
				std::ifstream file(path, std::ios::binary | std::ios::ate);
				const std::streamoff length = file.tellg();
				Check(length >= 8 && length <= budget, "Invalid SWF file size");
				std::vector<uint8_t> bytes(static_cast<size_t>(length));
				file.seekg(0);
				Check(bool(file.read(reinterpret_cast<char*>(bytes.data()), length)),
					"Could not read SWF library");
				Reader header(bytes);
				auto signature = header.Take(3);
				Check(signature[1] == 'W' && signature[2] == 'S', "Invalid SWF signature");
				header.U8();
				auto size = header.U32();
				Check(size >= 8 && size <= budget, "Invalid uncompressed SWF size");
				auto payload = header.Rest();
				if (signature[0] == 'C')
					body = Inflate(payload, size - 8);
				else
				{
					Check(
						signature[0] == 'F' && size == bytes.size(), "Unsupported SWF compression");
					body.assign(payload.begin(), payload.end());
				}

				Reader r(body);
				Bounds(r);
				rate = r.U16();
				r.U16();
				Check(rate > 0, "Invalid SWF frame rate");
				while (!r.Empty())
				{
					auto tag = Next(r);
					if (!tag.type)
						break;
					Reader record(tag.data);
					switch (tag.type)
					{
					case 2:
					case 22:
					case 32:
					case 20:
					case 36:
					case 39:
						definitions.emplace(record.U16(), tag);
						break;
					case 56:
					case 76:
					{
						const auto count = record.U16();
						for (unsigned i = 0; i < count; ++i)
						{
							auto id = record.U16();
							std::string name;
							while (auto ch = record.U8())
							{
								Check(name.size() < 4096, "Oversized SWF symbol name");
								name.push_back(char(ch));
							}

							Check(symbols.size() < 65536, "Too many SWF symbols");
							symbols.emplace(std::move(name), id);
						}

						break;
					}
					}
				}
			}
		};

		std::shared_ptr<const Library> Open(const std::filesystem::path& path)
		{
			static std::mutex mutex;
			static std::filesystem::path lastPath;
			static std::filesystem::file_time_type lastTime;
			static std::shared_ptr<const Library> last;
			std::scoped_lock lock(mutex);
			auto time = std::filesystem::last_write_time(path);
			if (!last || path != lastPath || time != lastTime)
			{
				last = std::make_shared<Library>(path);
				lastPath = path;
				lastTime = time;
			}

			return last;
		}

		struct Tint
		{
			std::array<int, 4> multiply{256, 256, 256, 256}, add{};
			uint8_t Apply(int value, size_t channel) const
			{
				return uint8_t(std::clamp(value * multiply[channel] / 256 + add[channel], 0, 255));
			}
		};

		Tint ColorTransform(Reader& r)
		{
			Tint tint;
			const bool add = r.Bits(1) != 0, mul = r.Bits(1) != 0;
			const auto n = r.Bits(4);
			if (mul)
				for (auto& v : tint.multiply)
					v = r.Signed(n);
			if (add)
				for (auto& v : tint.add)
					v = r.Signed(n);
			r.Align();
			return tint;
		}

		struct Layer
		{
			unsigned id{};
			Transform transform;
			Tint tint;
		};

		struct Scene
		{
			std::map<unsigned, Layer> layers;
			unsigned end{};
		};

		std::vector<Scene> Timeline(const Tag& tag)
		{
			Check(tag.type == 39, "SWF symbol is not a MovieClip");
			Reader r(tag.data);
			r.U16();
			const auto count = r.U16();
			Check(count && count <= 4096, "Invalid MovieClip frame count");
			std::map<unsigned, Layer> layers;
			std::vector<Scene> scenes;
			unsigned frame{};
			bool dirty = true;
			while (!r.Empty())
			{
				auto tagData = Next(r);
				Reader v(tagData.data);
				if (!tagData.type)
					break;
				switch (tagData.type)
				{
				case 26:
				{
					const auto flags = v.U8();
					const auto depth = v.U16();
					Check(!(flags & 0xf0), "Unsupported SWF placement");
					auto& layer = layers[depth];
					if (!(flags & 1))
						layer = Layer{};
					if (flags & 2)
						layer.id = v.U16();
					if (flags & 4)
						layer.transform = Matrix(v);
					if (flags & 8)
						layer.tint = ColorTransform(v);
					Check(layer.id && layers.size() <= 128, "Invalid SWF display list");
					dirty = true;
					break;
				}

				case 28:
					layers.erase(v.U16());
					dirty = true;
					break;
				case 1:
					Check(++frame <= count, "Exceeded SWF frame count");
					if (dirty)
					{
						scenes.push_back({layers, frame});
						dirty = false;
					}
					else
						scenes.back().end = frame;
					break;
				case 43:
					break; // Frame label.
				default:
					throw std::runtime_error("Unsupported MovieClip timeline tag");
				}
			}

			Check(frame == count && !scenes.empty(), "Incomplete MovieClip timeline");
			return scenes;
		}

		using Point = std::pair<int64_t, int64_t>;
		struct Edge
		{
			Point from, to, control;
			bool curved;
		};

		struct Fill
		{
			unsigned bitmap{};
			bool clipped{};
			bool smooth{};
			Transform matrix;
			std::array<uint8_t, 4> color{0, 0, 0, 255};
			std::vector<Edge> edges;
			Gdiplus::GraphicsPath path;
		};

		struct Shape
		{
			Rect rect{};
			std::vector<std::unique_ptr<Fill>> fills;
		};

		void BuildPath(Fill& fill)
		{
			// A fill can border several disjoint contours, including holes in glyphs.
			std::multimap<Point, size_t> outgoing;
			for (size_t i = 0; i < fill.edges.size(); ++i)
				outgoing.emplace(fill.edges[i].from, i);

			while (!outgoing.empty())
			{
				auto it = outgoing.begin();
				const Point origin = it->first;
				fill.path.StartFigure();
				do
				{
					const auto& edge = fill.edges[it->second];
					outgoing.erase(it);
					auto [x, y] = edge.from;
					auto [ex, ey] = edge.to;
					if (edge.curved)
					{
						auto [cx, cy] = edge.control;
						fill.path.AddBezier(float(x),
							float(y),
							float(x + 2 * cx) / 3,
							float(y + 2 * cy) / 3,
							float(ex + 2 * cx) / 3,
							float(ey + 2 * cy) / 3,
							float(ex),
							float(ey));
					}
					else
					{
						fill.path.AddLine(float(x), float(y), float(ex), float(ey));
					}

					if (edge.to == origin)
						break;
					it = outgoing.find(edge.to);
				} while (it != outgoing.end());
				fill.path.CloseFigure();
			}

			fill.edges = std::vector<Edge>{};
		}

		void ReadStyles(
			Reader& r, unsigned type, Shape& shape, unsigned& fillBits, unsigned& lineBits)
		{
			unsigned count = r.U8();
			if (count == 255 && type != 2)
				count = r.U16();
			Check(shape.fills.size() + count <= 4096, "SWF fill style limit exceeded");
			for (unsigned i = 0; i < count; ++i)
			{
				auto fill = std::make_unique<Fill>();
				const auto style = r.U8();
				if (style == 0)
				{
					for (size_t c = 0; c < (type == 32 ? 4u : 3u); ++c)
						fill->color[c] = r.U8();
				}
				else
				{
					Check(style >= 0x40 && style <= 0x43, "Unsupported SWF fill style");
					fill->clipped = (style & 1) != 0;
					fill->smooth = style < 0x42;
					fill->bitmap = r.U16();
					fill->matrix = Matrix(r);
				}

				shape.fills.push_back(std::move(fill));
			}

			Check(r.U8() == 0, "Unsupported SWF line style");
			fillBits = r.Bits(4);
			lineBits = r.Bits(4);
		}

		void ReadShape(const Tag& tag, Shape& shape, size_t& recordsLeft)
		{
			Check(tag.type == 2 || tag.type == 22 || tag.type == 32,
				"Unsupported SWF display object");
			Reader r(tag.data);
			r.U16();
			shape.rect = Bounds(r);
			unsigned fillBits{}, lineBits{}, left{}, right{}, base{};
			ReadStyles(r, tag.type, shape, fillBits, lineBits);
			auto readIndex = [&]
			{
				const unsigned index = r.Bits(fillBits);
				Check(!index || base + index <= shape.fills.size(), "Invalid SWF fill index");
				return index ? base + index : 0u;
			};

			Point position{};
			for (;;)
			{
				Check(recordsLeft > 0, "MovieClip exceeds the shape record limit");
				--recordsLeft;
				if (!r.Bits(1))
				{
					const unsigned flags = r.Bits(5);
					if (!flags)
						break;
					if (flags & 1)
					{
						const auto n = r.Bits(5);
						position = {r.Signed(n), r.Signed(n)};
					}

					if (flags & 2)
						left = readIndex();
					if (flags & 4)
						right = readIndex();
					if (flags & 8)
						r.Bits(lineBits);
					if (flags & 16)
					{
						base = static_cast<unsigned>(shape.fills.size());
						ReadStyles(r, tag.type, shape, fillBits, lineBits);
					}

					continue;
				}

				const bool straight = r.Bits(1) != 0;
				const unsigned n = r.Bits(4) + 2;
				Edge edge{position, {}, {}, !straight};
				if (straight)
				{
					if (r.Bits(1))
					{
						position.first += r.Signed(n);
						position.second += r.Signed(n);
					}
					else if (r.Bits(1))
						position.second += r.Signed(n);
					else
						position.first += r.Signed(n);
				}
				else
				{
					edge.control = {position.first + r.Signed(n), position.second + r.Signed(n)};
					position = {
						edge.control.first + r.Signed(n), edge.control.second + r.Signed(n)};
				}

				edge.to = position;
				if (left == right)
					continue;
				if (right)
					shape.fills[right - 1]->edges.push_back(edge);
				if (left)
				{
					std::swap(edge.from, edge.to);
					shape.fills[left - 1]->edges.push_back(edge);
				}
			}

			for (const auto& fill : shape.fills)
				BuildPath(*fill);
		}

		struct Surface
		{
			std::vector<uint8_t> bgra;
			std::unique_ptr<Gdiplus::Bitmap> image;
		};

		Surface ReadBitmap(const Tag& tag, const Tint& tint)
		{
			Check(tag.type == 36 || tag.type == 20, "Unsupported SWF bitmap");
			Reader r(tag.data);
			r.U16();
			Check(r.U8() == 5, "Unsupported SWF bitmap pixel format");
			const auto w = r.U16(), h = r.U16();
			Check(w && h && w <= 8192 && h <= 8192, "Invalid SWF bitmap dimensions");
			Surface surface;
			surface.bgra = Inflate(r.Rest(), size_t(w) * h * 4);
			for (size_t i = 0; i < surface.bgra.size(); i += 4)
			{
				auto* p = surface.bgra.data() + i;
				const int a = tag.type == 36 ? p[0] : 255;
				const auto channel = [a, &tint](int premult, size_t c)
				{ return tint.Apply(a ? std::min(255, (premult * 255 + a / 2) / a) : 0, c); };
				const std::array<uint8_t, 4> rgba{
					channel(p[1], 0), channel(p[2], 1), channel(p[3], 2), tint.Apply(a, 3)};
				p[0] = rgba[2];
				p[1] = rgba[1];
				p[2] = rgba[0];
				p[3] = rgba[3];
			}

			surface.image = std::make_unique<Gdiplus::Bitmap>(
				w, h, w * 4, PixelFormat32bppARGB, surface.bgra.data());
			return surface;
		}

		// Flash extends the outermost texels of a clipped fill. GDI+ WrapModeClamp
		// instead leaves the area outside the texture transparent. Draw the center,
		// edge strips and corners through the same transformed shape clip.
		void DrawClippedBitmap(
			Gdiplus::Graphics& graphics, const Fill& fill, Surface& surface, Gdiplus::Matrix& uv)
		{
			using namespace Gdiplus;
			const int width = static_cast<int>(surface.image->GetWidth());
			const int height = static_cast<int>(surface.image->GetHeight());
			const auto inverse = std::unique_ptr<Gdiplus::Matrix>(uv.Clone());
			RectF bounds;
			Check(inverse && inverse->Invert() == Ok &&
					  fill.path.GetBounds(&bounds, inverse.get()) == Ok,
				"Invalid clipped bitmap transform");
			const float xs[]{std::min(0.f, std::floor(bounds.X)),
				0.f,
				float(width),
				std::max(float(width), std::ceil(bounds.GetRight()))};
			const float ys[]{std::min(0.f, std::floor(bounds.Y)),
				0.f,
				float(height),
				std::max(float(height), std::ceil(bounds.GetBottom()))};
			const auto state = graphics.Save();
			Check(graphics.SetClip(&fill.path, CombineModeIntersect) == Ok &&
					  graphics.MultiplyTransform(&uv) == Ok,
				"Could not clip bitmap fill");
			graphics.SetInterpolationMode(
				fill.smooth ? InterpolationModeBilinear : InterpolationModeNearestNeighbor);
			graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
			ImageAttributes attributes;
			attributes.SetWrapMode(WrapModeTileFlipXY);
			for (int y = 0; y < 3; ++y)
			{
				for (int x = 0; x < 3; ++x)
				{
					if (xs[x + 1] <= xs[x] || ys[y + 1] <= ys[y])
						continue;
					const int sx = x == 2 ? width - 1 : 0, sy = y == 2 ? height - 1 : 0;
					const int sw = x == 1 ? width : 1, sh = y == 1 ? height : 1;
					Bitmap strip(sw,
						sh,
						width * 4,
						PixelFormat32bppARGB,
						surface.bgra.data() + (size_t(sy) * width + sx) * 4);
					const RectF dest(xs[x], ys[y], xs[x + 1] - xs[x], ys[y + 1] - ys[y]);
					Check(
						graphics.DrawImage(
							&strip, dest, 0.f, 0.f, float(sw), float(sh), UnitPixel, &attributes) ==
							Ok,
						"Could not draw clipped bitmap");
				}
			}

			graphics.Restore(state);
		}

	} // namespace

	Support::ImageAnimation LoadSwfAnimation(const std::filesystem::path& file, std::string_view symbol,
		const std::atomic_bool& cancelled)
	{
		using namespace Gdiplus;
		Check(!cancelled.load(), "Cancelled");
		GdiSession session;
		const auto library = Open(file);
		auto name = library->symbols.find(symbol);
		Check(name != library->symbols.end(), "MovieClip symbol missing from SWF");
		auto scenes = Timeline(library->Definition(name->second));
		std::map<unsigned, Shape> shapes;
		size_t recordsLeft = 262144;
		float minX = INFINITY, minY = INFINITY, maxX = -INFINITY, maxY = -INFINITY, density = 1;
		for (const auto& scene : scenes)
			for (const auto& [depth, layer] : scene.layers)
			{
				Check(!cancelled.load(), "Cancelled");
				auto [it, inserted] = shapes.try_emplace(layer.id);
				auto& shape = it->second;
				if (inserted)
					ReadShape(library->Definition(layer.id), shape, recordsLeft);
				const auto& m = layer.transform;
				for (int x : {shape.rect.left, shape.rect.right})
					for (int y : {shape.rect.top, shape.rect.bottom})
					{
						auto point = m.Point(float(x), float(y));
						minX = std::min(minX, point.X);
						minY = std::min(minY, point.Y);
						maxX = std::max(maxX, point.X);
						maxY = std::max(maxY, point.Y);
					}
				for (const auto& fill : shape.fills)
					if (fill->bitmap)
					{
						auto f = fill->matrix;
						const float step = std::hypot(m.a * f.a + m.c * f.b, m.b * f.a + m.d * f.b);
						if (step > 0)
							density = std::max(density, std::min(2.f, 20.f / step));
					}
			}
		const float scale = density / 20.f;
		auto w = std::ceil((maxX - minX) * scale), h = std::ceil((maxY - minY) * scale);
		Check(w >= 1 && h >= 1 && w <= 8192 && h <= 8192, "Invalid MovieClip bounds");
		Support::ImageAnimation result;
		result.width = uint32_t(w);
		result.height = uint32_t(h);
		result.plays = 0;
		result.rasterScale = density;
		size_t bytes = size_t(result.width) * result.height * 4;
		Check(scenes.size() <= budget / bytes, "MovieClip exceeds decoded frame budget");
		for (const auto& scene : scenes)
		{
			Check(!cancelled.load(), "Cancelled");
			std::vector<uint8_t> pixels(bytes);
			{
				Bitmap target(result.width,
					result.height,
					result.width * 4,
					PixelFormat32bppARGB,
					pixels.data());
				Graphics graphics(&target);
				graphics.SetSmoothingMode(SmoothingModeAntiAlias);
				graphics.SetInterpolationMode(InterpolationModeHighQualityBilinear);
				for (const auto& [depth, layer] : scene.layers)
				{
					const auto& shape = shapes.at(layer.id);
					const auto m = layer.transform;
					Gdiplus::Matrix world(m.a * scale,
						m.b * scale,
						m.c * scale,
						m.d * scale,
						(m.x - minX) * scale,
						(m.y - minY) * scale);
					Check(graphics.SetTransform(&world) == Ok, "Invalid layer transform");
					for (const auto& fill : shape.fills)
					{
						if (!fill->path.GetPointCount())
							continue;
						if (fill->bitmap)
						{
							Check(!cancelled.load(), "Cancelled");
							auto surface =
								ReadBitmap(library->Definition(fill->bitmap), layer.tint);
							const auto f = fill->matrix;
							Gdiplus::Matrix uv(f.a, f.b, f.c, f.d, f.x, f.y);
							if (fill->clipped)
							{
								DrawClippedBitmap(graphics, *fill, surface, uv);
								continue;
							}

							TextureBrush brush(surface.image.get(), WrapModeTile);
							graphics.SetInterpolationMode(fill->smooth
															  ? InterpolationModeHighQualityBilinear
															  : InterpolationModeNearestNeighbor);
							Check(brush.SetTransform(&uv) == Ok &&
									  graphics.FillPath(&brush, &fill->path) == Ok,
								"Could not render bitmap fill");
						}
						else
						{
							auto c = fill->color;
							for (size_t i = 0; i < 4; ++i)
								c[i] = layer.tint.Apply(c[i], i);
							SolidBrush brush(Color(c[3], c[0], c[1], c[2]));
							Check(graphics.FillPath(&brush, &fill->path) == Ok,
								"Could not render vector fill");
						}
					}
				}
			}

			for (size_t i = 0; i < bytes; i += 4)
				std::swap(pixels[i], pixels[i + 2]);
			const auto end = std::chrono::milliseconds(
				(uint64_t(scene.end) * 256000 + library->rate / 2) / library->rate);
			result.frames.push_back({std::move(pixels), end});
		}

		return result;
	}
} // namespace DearModdingUI::Media
