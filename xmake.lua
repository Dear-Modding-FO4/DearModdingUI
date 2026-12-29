includes("Depends/commonlibf4")

local plugin_name = "DearModdingUI"
local plugin_version = "0.2.7"

local function project_dir(relative)
    return path.join(os.projectdir(), relative)
end

-- The gitignored in-game test client and its MCM data, absent on CI.
local local_fixtures = os.isdir(project_dir("fixtures"))

-- Project-script OS access is read-only; build callbacks supply filesystem writes.
local function copy_translations(data_root, build_os)
    local destination = path.join(data_root, "Interface/Translations")
    build_os.mkdir(destination)
    for _, translation in ipairs(build_os.files(project_dir("data/Interface/Translations/*.txt"))) do
        build_os.cp(translation, destination .. "/")
    end
end

local function copy_mcm_fixture_data(destination, build_os)
    local source = project_dir("fixtures/mcm/data")
    for _, required in ipairs({
        "DMUITests.esp",
        "Scripts/DMUITestQuest.pex",
        "Scripts/DMUITestFunctions.pex",
        "MCM/Config/DMUITests/config.json",
        "MCM/Config/DMUITests/settings.ini",
        "MCM/Config/DMUITests/keybinds.json"
    }) do
        if not build_os.isfile(path.join(source, required)) then
            raise("missing local MCM test fixture: %s", path.join(source, required))
        end
    end
    build_os.mkdir(destination)
    build_os.cp(path.join(source, "*"), destination)
end

local function canonical_path(value)
    return path.normalize(path.absolute(value)):lower()
end

local function path_is_within(value, root)
    local candidate = canonical_path(value)
    local parent = canonical_path(root)
    if candidate == parent then
        return true
    end
    if candidate:sub(1, #parent) ~= parent then
        return false
    end
    local separator = candidate:sub(#parent + 1, #parent + 1)
    return separator == "/" or separator == "\\"
end

local configured_release_variant

local function release_variant()
    return configured_release_variant or "release"
end

local function plugin_output_dir()
    return project_dir(path.join(
        ".Build",
        release_variant(),
        "F4SE",
        "Plugins"
    ))
end

local function plugin_object_dir(name)
    return path.join(".LinkConf/xmake", release_variant(), name)
end

local function disable_commonlib_auto_install(target)
    -- Package assembly owns deployment, so CommonLib must have no install map.
    target:set("installfiles")
    target:set(
        "installdir",
        project_dir(path.join(
            ".Build",
            "no-auto-install",
            release_variant(),
            target:name()
        ))
    )
end

set_project(plugin_name)
set_version(plugin_version)
set_license("GPL-3.0")
set_allowedplats("windows")
set_allowedarchs("x64")
set_allowedmodes("release")
set_defaultmode("release")
set_arch("x64")
set_languages("c++23")
set_toolchains("msvc")
set_warnings("all")
set_runtimes("MT")
set_config("builddir", ".LinkConf/xmake")
set_policy("build.fence", true)

option("msvc_package_toolchain", function()
    set_showmenu(false)

    on_check(function(option)
        os.setenv("CC", "cl")
        os.setenv("CXX", "cl")
        option:enable(true)
    end)
end)

option("test-release", function()
    set_default(false)
    set_showmenu(true)
    set_description("Build the diagnostic test distribution and DMUI test client")
end)

configured_release_variant = has_config("test-release") and "test" or "release"

option("release-identity", function()
    set_default("")
    set_showmenu(true)
    set_description("Version shown by the build and named in packages, such as 0.2.5-dev.3")
end)

-- F4SE reports plugin_version; the identity also tells dev builds apart.
local function product_version(identity)
    return identity and identity ~= "" and identity or plugin_version
end

local configured_product_version = product_version(get_config("release-identity"))

local function configure_dmui_target()
    set_optimize("fastest")
    add_defines("NDEBUG", "NOMINMAX", "WIN32_LEAN_AND_MEAN")
    add_cxxflags("/permissive-", "/Zc:preprocessor", { public = true })
end

local source_sets = {
    core = {
        "src/DearModdingUI/host/Diagnostics.cpp",
        "src/DearModdingUI/host/HeldInput.cpp",
        "src/DearModdingUI/host/Actions.cpp",
        "src/DearModdingUI/host/FieldRegistry.cpp",
        "src/DearModdingUI/host/PageFilter.cpp",
        "src/DearModdingUI/host/IconResolution.cpp",
        "src/DearModdingUI/host/MenuDismissal.cpp",
        "src/DearModdingUI/host/ModalCoordinator.cpp",
        "src/DearModdingUI/host/OverlayFocus.cpp",
        "src/DearModdingUI/host/PointerRouting.cpp",
        "src/DearModdingUI/host/ControllerNavigation.cpp",
        "src/DearModdingUI/host/Registry*.cpp",
        "src/DearModdingUI/host/RenderExecution.cpp",
        "src/DearModdingUI/host/Status.cpp",
        "src/DearModdingUI/host/ui/*.cpp",
        "src/DearModdingUI/controls/Button.cpp",
        "src/DearModdingUI/controls/Canvas.cpp",
        "src/DearModdingUI/controls/Choice.cpp",
        "src/DearModdingUI/controls/ColorEdit.cpp",
        "src/DearModdingUI/controls/Controls.cpp",
        "src/DearModdingUI/controls/Faq.cpp",
        "src/DearModdingUI/controls/FieldFeedback.cpp",
        "src/DearModdingUI/controls/Highlight.cpp",
        "src/DearModdingUI/controls/KeyCapture.cpp",
        "src/DearModdingUI/controls/KeyHints.cpp",
        "src/DearModdingUI/controls/LinkRow.cpp",
        "src/DearModdingUI/controls/Motion.cpp",
        "src/DearModdingUI/controls/Numeric.cpp",
        "src/DearModdingUI/controls/FieldRow.cpp",
        "src/DearModdingUI/controls/Layout.cpp",
        "src/DearModdingUI/controls/Panel.cpp",
        "src/DearModdingUI/controls/Table.cpp",
        "src/DearModdingUI/controls/Section.cpp",
        "src/DearModdingUI/controls/Segments.cpp",
        "src/DearModdingUI/controls/ShortcutChord.cpp",
        "src/DearModdingUI/controls/Spinner.cpp",
        "src/DearModdingUI/controls/StringList.cpp",
        "src/DearModdingUI/controls/TextInput.cpp",
        "src/DearModdingUI/controls/TextRuns.cpp",
        "src/DearModdingUI/controls/TextSpans.cpp",
        "src/DearModdingUI/controls/TextViewer.cpp",
        "src/DearModdingUI/controls/Toggle.cpp",
        "src/DearModdingUI/controls/Tooltip.cpp",
        "src/DearModdingUI/navigation/CommandPalette.cpp",
        "src/DearModdingUI/navigation/Navigation*.cpp",
        "src/DearModdingUI/navigation/SidebarView.cpp",
        "src/DearModdingUI/pages/Health.cpp",
        "src/DearModdingUI/pages/Home.cpp",
        "src/DearModdingUI/settings/HostSettingsHealthState.cpp",
        "src/DearModdingUI/settings/HostSettingsColorControls.cpp",
        "src/DearModdingUI/settings/HostSettingsPersistence.cpp",
        "src/DearModdingUI/presentation/BlurPipelineState.cpp",
        "src/DearModdingUI/presentation/FontCatalog.cpp",
        "src/DearModdingUI/presentation/Logo.cpp",
        "src/DearModdingUI/presentation/Presentation*.cpp",
        "src/DearModdingUI/presentation/images/*.cpp",
        "src/Support/CaseFold.cpp",
        "src/Support/Runtime.cpp",
        "src/DearModdingUI/presentation/ThemeColors.cpp",
        "src/DearModdingUI/presentation/ThemeLayout.cpp",
        "src/Platform/files/ExternalOpen.cpp",
        "src/Platform/files/FileMove.cpp",
        "src/Platform/input/CursorLoader.cpp",
        "src/Platform/input/EngineFocus.cpp",
        "src/Platform/input/EngineKeys.cpp",
        "src/Platform/input/ThreadMessageTap.cpp",
        "src/Platform/settings/GameColors.cpp",
        "src/Platform/localization/TranslationFiles.cpp",
        "src/DearModdingUI/localization/Localization.cpp"
    },
    ui = {
        "src/DearModdingUI/host/Host*.cpp",
        "src/DearModdingUI/host/Shell.cpp",
        "src/DearModdingUI/host/ToggleHint.cpp",
        "src/DearModdingUI/pages/HostPageViews.cpp",
        "src/DearModdingUI/settings/HostSettings.cpp",
        "src/DearModdingUI/settings/HostSettingsView.cpp",
        "src/DearModdingUI/presentation/BackgroundBlur.cpp",
        "src/DearModdingUI/presentation/Theme.cpp",
        "src/Platform/fonts/SystemFonts.cpp"
    },
    runtime = {
        "src/Main.cpp",
        "src/Platform/menus/FrameMenu.cpp",
        "src/Platform/menus/HiddenMenu.cpp",
        "src/Platform/menus/HostMenu.cpp",
        "src/Platform/input/GameInput.cpp",
        "src/Platform/menus/StartMenuEntry.cpp",
        "src/Platform/rendering/**.cpp",
        "src/Support/Detours.cpp",
    },
    navigation_preview = {
        "tools/preview/navigation/NavigationPreview.cpp"
    }
}

local function add_source_sets(...)
    for _, name in ipairs({...}) do
        add_files(table.unpack(source_sets[name]))
    end
end

-- Each HLSL entry is compiled once at build time into an embedded bytecode header.
local shader_entries = {
    ["BackgroundBlurDownsample.hlsl"] = {
        { entry = "VS_Main", profile = "vs_5_0", name = "BackgroundBlurDownsampleVS" },
        { entry = "PS_Main", profile = "ps_5_0", name = "BackgroundBlurDownsamplePS" }
    },
    ["BackgroundBlurGaussian.hlsl"] = {
        { entry = "PS_Horizontal", profile = "ps_5_0", name = "BackgroundBlurHorizontalPS" },
        { entry = "PS_Vertical", profile = "ps_5_0", name = "BackgroundBlurVerticalPS" }
    },
    ["BackgroundBlurComposite.hlsl"] = {
        { entry = "PS_Main", profile = "ps_5_0", name = "BackgroundBlurCompositePS" }
    },
    ["StraightAlpha.hlsl"] = {
        { entry = "CS_Main", profile = "cs_5_0", name = "StraightAlphaCS" }
    }
}

local function shader_header_root(target)
    return path.join(target:autogendir(), "shaders")
end

rule("dmui.shaders", function()
    set_extensions(".hlsl")

    on_load(function(target)
        target:add("includedirs", shader_header_root(target))
    end)

    before_buildcmd_file(function(target, batchcmds, sourcefile, opt)
        local entries = shader_entries[path.filename(sourcefile)]
        if not entries then
            raise("shader %s has no declared entry points", sourcefile)
        end
        local msvc = target:toolchain("msvc")
        local envs = msvc and msvc:runenvs() or {}
        local sdk_bin = envs.WindowsSdkVerBinPath
        local fxc = sdk_bin and path.join(sdk_bin, "x64", "fxc.exe")
        if not fxc or not os.isfile(fxc) then
            raise("fxc was not found in the Windows SDK")
        end
        local output_root = path.join(shader_header_root(target), "DearModdingUI", "shaders")
        batchcmds:mkdir(output_root)
        local outputs = {}
        for _, shader in ipairs(entries) do
            local header = path.join(output_root, shader.name .. ".h")
            batchcmds:show_progress(opt.progress, "${color.build.object}compiling.shader %s:%s",
                sourcefile, shader.entry)

			if not is_host("linux") then
				batchcmds:vrunv(fxc, {
					"/nologo", "/Ges", "/O3",
					"/E", shader.entry,
					"/T", shader.profile,
					"/Vn", "g_" .. shader.name,
					"/Fh", header,
					path(sourcefile)
				})
			else
				batchcmds:vrunv("wine", {
					fxc,
					"/nologo", "/Ges", "/O3",
					"/E", shader.entry,
					"/T", shader.profile,
					"/Vn", "g_" .. shader.name,
					"/Fh", header,
					path(sourcefile)
				})

				batchcmds:vrunv("sed", {
					"-i",
					"/#endif/c\\#endif",
					header
				})
			end

            table.insert(outputs, header)
        end
        batchcmds:add_depfiles(sourcefile)
        local oldest
        for _, header in ipairs(outputs) do
            local mtime = os.mtime(header)
            oldest = oldest and math.min(oldest, mtime) or mtime
        end
        batchcmds:set_depmtime(oldest)
        batchcmds:set_depcache(target:dependfile(outputs[1]))
    end)
end)

local function add_shaders()
    add_rules("dmui.shaders")
    add_files("src/DearModdingUI/presentation/shaders/*.hlsl")
end

target("imgui", function()
    set_kind("static")
    set_arch("x64")
    set_languages("c++latest")
    set_optimize("fastest")
    set_runtimes("MT")
    set_symbols("debug")
    set_exceptions("cxx")
    set_targetdir(project_dir(".Lib/xmake"))
    set_objectdir(".LinkConf/xmake/imgui")
    set_dependir(".LinkConf/xmake/imgui/deps")

    add_files(
        "Depends/imgui/imgui.cpp",
        "Depends/imgui/imgui_demo.cpp",
        "Depends/imgui/imgui_draw.cpp",
        "Depends/imgui/imgui_tables.cpp",
        "Depends/imgui/imgui_widgets.cpp",
        "src/Platform/imgui/ImGuiWin32Integration.cpp",
        "Depends/imgui/backends/imgui_impl_dx11.cpp"
    )

    add_includedirs("Depends/imgui", { public = true })
    add_includedirs("include")

    -- Hatch clients build the commit the API names, so it must be this one.
    on_config(function(target)
        local api = io.readfile(path.join(os.projectdir(),
            "Depends/commonlibf4/lib/dearmoddingui-api/include/DearModdingUI/API.h"))
        local named = api:match('#define DMUI_IMGUI_COMMIT "(%x+)"')
        local built = try { function()
            return os.iorunv("git", { "-C", path.join(os.projectdir(), "Depends/imgui"), "rev-parse", "HEAD" })
        end }
        if built and named ~= built:trim() then
            raise("Depends/imgui is at " .. built:trim() .. " but DMUI_IMGUI_COMMIT names " .. tostring(named))
        end
    end)
    add_defines("NDEBUG", "_LIB")
    add_cxxflags(
        "/Ob2",
        "/Oi",
        "/Ot",
        "/Gy",
        "/GS",
        "/arch:AVX",
        "/fp:fast",
        "/permissive-",
        "/sdl",
        "/MP",
        { force = true }
    )
end)

target("dmui-mcm", function()
    set_kind("static")
    set_default(false)
    configure_dmui_target()
    set_exceptions("cxx")
    set_targetdir(project_dir(".Lib/xmake"))
    set_objectdir(".LinkConf/xmake/dmui-mcm")
    set_dependir(".LinkConf/xmake/dmui-mcm/deps")

    add_files("mcm/src/**.cpp")
    add_headerfiles("mcm/include/**.h")
    add_includedirs("mcm/include", { public = true })
    add_includedirs("Depends/nlohmann-json/single_include")
    add_includedirs("include")
end)

target("dmui-mcm-adapter", function()
    set_kind("static")
    set_default(false)
    configure_dmui_target()
    set_exceptions("cxx")
    set_targetdir(project_dir(".Lib/xmake"))
    set_objectdir(".LinkConf/xmake/dmui-mcm-adapter")
    set_dependir(".LinkConf/xmake/dmui-mcm-adapter/deps")

    add_deps("dmui-mcm")
    add_files("mcm/adapters/src/**.cpp")
    add_headerfiles("mcm/adapters/include/**.h")
    add_includedirs(
        "mcm/adapters/include",
        "Depends/commonlibf4/lib/dearmoddingui-api/include",
        { public = true }
    )
    add_includedirs("include")
end)

target("dmui-tests", function()
    set_kind("binary")
    configure_dmui_target()
    set_targetdir(project_dir(".Build/Tests"))
    add_defines('DMUI_VERSION="' .. configured_product_version .. '"')
    set_objectdir(".LinkConf/xmake/dmui-tests")
    set_dependir(".LinkConf/xmake/dmui-tests/deps")

    add_deps("imgui", "dmui-mcm")
    add_source_sets("core", "navigation_preview")
    add_shaders()
    add_files(
        "tests/**.cpp",
        "Depends/commonlibf4/lib/dearmoddingui-api/Tests/CompileHostAPILayout.cpp"
    )
    add_includedirs(
        "tools/preview/include",
        "tools/build-support/include",
        "tests",
        "src",
        "include",
        "Depends",
        "Depends/toml11/single_include",
        "Depends/commonlibf4/include",
        "Depends/commonlibf4/lib/commonlib-shared/include",
        "Depends/commonlibf4/lib/dearmoddingui-api/include"
    )
    add_defines("DMUI_UI_TESTING", "DMUI_PREVIEW")
    add_syslinks("d3d11", "dxgi", "d3dcompiler", "shell32", "windowscodecs", "ole32")

    after_build(function(target)
        copy_translations(path.join(target:targetdir(), "Data"), os)
    end)
end)

target("dmui-preview", function()
    set_kind("binary")
    configure_dmui_target()
    set_symbols("debug")
    set_exceptions("cxx")
    set_targetdir(project_dir(".Build/Preview"))
    add_defines('DMUI_VERSION="' .. configured_product_version .. '"')
    set_objectdir(".LinkConf/xmake/dmui-preview")
    set_dependir(".LinkConf/xmake/dmui-preview/deps")

    add_deps("imgui", "dmui-mcm", "dmui-mcm-adapter")
    add_deps("DearModdingUI-ABI2", { inherit = false })
    add_source_sets("core", "ui", "navigation_preview")
    add_shaders()
    add_files(
        "tools/preview/*.cpp",
        "Depends/commonlibf4/lib/dearmoddingui-api/examples/plugin/PluginExample.cpp"
    )
    add_includedirs(
        "compat/abi2/include",
        "tools/preview/include",
        "tools/preview",
        "tools/preview/navigation",
        "tools/build-support/include",
        "src",
        "include",
        "Depends",
        "Depends/toml11/single_include",
        "Depends/commonlibf4/lib/dearmoddingui-api/include"
    )
    add_defines("_CRT_SECURE_NO_WARNINGS", "DMUI_PREVIEW")
    add_syslinks(
        "d3d11",
        "dxgi",
        "windowscodecs",
        "ole32",
        "shell32",
        "user32",
        "gdi32",
        "imm32",
        "dwmapi"
    )

    after_build(function(target)
        local data_root = path.join(target:targetdir(), "Data")
        local plugins = path.join(data_root, "F4SE/Plugins")
        os.mkdir(plugins)
        os.cp(
            path.join(project_dir("data/F4SE/Plugins"), "*"),
            plugins
        )
        local legacy = target:dep("DearModdingUI-ABI2"):targetfile()
        local legacy_dir = path.join(target:targetdir(), "DearModdingUI")
        os.mkdir(legacy_dir)
        os.cp(legacy, legacy_dir .. "/")
        if local_fixtures then
            copy_mcm_fixture_data(data_root, os)
        end
        -- The fixture copy replaces Data/Interface, so translations go last.
        copy_translations(data_root, os)
    end)
end)

-- Serves mods built for ABI 2: the 0.2.7 host's own code, with fonts, input,
-- overlays and dialogs handed to the ABI 3 host.
target("DearModdingUI-ABI2", function()
    set_kind("shared")
    configure_dmui_target()
    set_symbols("debug")
    set_exceptions("cxx")
    set_targetdir(path.join(plugin_output_dir(), "DearModdingUI"))
    set_objectdir(plugin_object_dir("DearModdingUI-ABI2"))
    set_dependir(path.join(plugin_object_dir("DearModdingUI-ABI2"), "deps"))
    add_deps("imgui")
    -- DMUI_PREVIEW keeps the 0.2 host from reading or pausing the game itself.
    add_defines('DMUI_VERSION="0.2.7"', "_CRT_SECURE_NO_WARNINGS", "DMUI_PREVIEW")
    add_includedirs("compat/abi2/include", "Depends")

    add_files("compat/abi2/src/Host3.cpp", {
        includedirs = "Depends/commonlibf4/lib/dearmoddingui-api/include"
    })
    local old = {
        includedirs = {
            "compat/abi2/src",
            "compat/abi2/host/src",
            "compat/abi2/host/include",
            "compat/abi2/api/include",
            "Depends/toml11/single_include"
        }
    }
    add_files(
        "compat/abi2/src/Host2.cpp",
        "compat/abi2/src/Platform2.cpp",
        "compat/abi2/src/Theme2.cpp",
        old)
    for _, file in ipairs({
        "DearModdingUI/host/Diagnostics.cpp",
        "DearModdingUI/host/Host*.cpp",
        "DearModdingUI/host/Hotkeys.cpp",
        "DearModdingUI/host/IconResolution.cpp",
        "DearModdingUI/host/ModalCoordinator.cpp",
        "DearModdingUI/host/OverlayFocus.cpp",
        "DearModdingUI/host/PointerRouting.cpp",
        "DearModdingUI/host/Registry*.cpp",
        "DearModdingUI/host/RenderExecution.cpp",
        "DearModdingUI/host/Status.cpp",
        "DearModdingUI/host/UIAdapter*.cpp",
        "DearModdingUI/controls/*.cpp",
        "DearModdingUI/navigation/Navigation.cpp",
        "DearModdingUI/presentation/Presentation*.cpp",
        "DearModdingUI/presentation/ThemeColors.cpp",
        "DearModdingUI/presentation/ThemeLayout.cpp",
        "DearModdingUI/presentation/images/*.cpp",
        "DearModdingUI/localization/Localization.cpp",
        "Platform/files/ExternalOpen.cpp",
        "Platform/input/EngineKeys.cpp",
        "Platform/localization/TranslationFiles.cpp",
        "Support/Runtime.cpp"
    }) do
        add_files("compat/abi2/host/src/" .. file, old)
    end
    add_syslinks("d3d11", "dxgi", "windowscodecs", "ole32", "shell32", "user32")
end)

-- ABI 2 mods for the preview's --abi2-mod: the 2.2 kit's example and a probe.
if local_fixtures then
    for name, file in pairs({
        ["dmui-abi2-example"] = "compat/abi2/api/examples/plugin/PluginExample.cpp",
        ["dmui-abi2-probe"] = "fixtures/abi2/Probe.cpp"
    }) do
        target(name, function()
            set_kind("shared")
            set_default(false)
            configure_dmui_target()
            set_exceptions("cxx")
            set_targetdir(project_dir(".Build/Preview"))
            set_objectdir(".LinkConf/xmake/" .. name)
            set_dependir(".LinkConf/xmake/" .. name .. "/deps")
            add_files(file)
            if name == "dmui-abi2-example" then
                add_files("fixtures/abi2/Load.cpp")
            end
            add_includedirs("compat/abi2/host/tools/build-support/include", "compat/abi2/api/include")
        end)
    end
end

target(plugin_name, function()
    add_options("test-release")
    set_kind("shared")
    configure_dmui_target()
    set_symbols("debug")
    set_exceptions("cxx")
    set_targetdir(plugin_output_dir())
    add_defines('DMUI_VERSION="' .. configured_product_version .. '"')
    set_objectdir(plugin_object_dir("DearModdingUI"))
    set_dependir(path.join(plugin_object_dir("DearModdingUI"), "deps"))

    add_rules("commonlibf4.plugin", {
        name = plugin_name,
        author = "Dear Modding FO4",
        description = "Shared Dear ImGui menu host for Fallout 4"
    })
    add_deps("commonlibf4")

    on_config(function(target)
        if release_variant() == "test" and not local_fixtures then
            raise("--test-release=y requires local fixtures in the gitignored fixtures/ folder")
        end
        disable_commonlib_auto_install(target)
    end)

    add_deps("imgui")
    add_source_sets("core", "ui", "runtime")
    add_shaders()
    add_headerfiles("include/**.h", "src/**.h")
    add_extrafiles("data/**", "README.md", "THIRD_PARTY_NOTICES.md")
    add_includedirs(
        "compat/abi2/include",
        "include",
        "Depends",
        "Depends/toml11/single_include"
    )
    add_defines("_CRT_SECURE_NO_WARNINGS")
    add_syslinks("d3d11", "dxgi", "shell32", "windowscodecs", "ole32")
    set_pcxxheader("Depends/commonlibf4/include/F4SE/Impl/PCH.h")

end)

target("DearModdingUI-MCM", function()
    set_default(false)
    add_options("test-release")
    configure_dmui_target()
    set_symbols("debug")
    set_exceptions("cxx")
    set_targetdir(plugin_output_dir())
    set_objectdir(plugin_object_dir("DearModdingUI-MCM"))
    set_dependir(path.join(plugin_object_dir("DearModdingUI-MCM"), "deps"))

    add_rules("commonlibf4.plugin", {
        name = "DearModdingUI-MCM",
        author = "Dear Modding FO4",
        description = "Mod Configuration Menu compatibility client for DearModdingUI"
    })

    on_config(function(target)
        disable_commonlib_auto_install(target)
    end)

    add_deps("dmui-mcm", "dmui-mcm-adapter")
    add_rules("dmui.shaders")
    add_files(
        "mcm/runtime/shaders/*.hlsl",
        "mcm/runtime/src/**.cpp",
        "src/Platform/files/FileMove.cpp",
        "src/Platform/input/EngineKeys.cpp",
        "src/Platform/localization/TranslationFiles.cpp"
    )
    add_headerfiles("mcm/runtime/include/**.h")
    add_extrafiles("mcm/README.md")
    add_includedirs(
        "mcm/runtime/include",
        "Depends/commonlibf4/lib/dearmoddingui-api/include",
        "include",
        "Depends"
    )
    set_pcxxheader("Depends/commonlibf4/include/F4SE/Impl/PCH.h")
end)

if local_fixtures and has_config("test-release") then
target("dmui-test-client", function()
    add_options("test-release")
    set_kind("shared")
    set_version("0.1.0")
    configure_dmui_target()
    set_symbols("debug")
    set_exceptions("cxx")
    set_targetdir(plugin_output_dir())
    set_objectdir(plugin_object_dir("dmui-test-client"))
    set_dependir(path.join(plugin_object_dir("dmui-test-client"), "deps"))

    add_rules("commonlibf4.plugin", {
        name = "dmui-test-client",
        author = "Dear Modding FO4",
        description = "DearModdingUI showcase clients and in-game checks"
    })
    add_deps("commonlibf4")
    -- The catalog draws raw ImGui through the hatch, as a mod would.
    add_deps("imgui")

    on_config(function(target)
        disable_commonlib_auto_install(target)
        target:set(
            "configvar",
            "COMMONLIB_PROJECT_NAME",
            "Dear Modding UI Tests"
        )
        target:set("configvar", "COMMONLIB_PROJECT_VERSION", "0.1.0")
        target:set("configvar", "COMMONLIB_PROJECT_VERSION_MAJOR", 0)
        target:set("configvar", "COMMONLIB_PROJECT_VERSION_MINOR", 1)
        target:set("configvar", "COMMONLIB_PROJECT_VERSION_PATCH", 0)
    end)

    add_files(
        "fixtures/test-client/*.cpp",
        "tools/preview/Catalog.cpp",
        "Depends/commonlibf4/lib/dearmoddingui-api/examples/plugin/PluginExample.cpp"
    )
    add_headerfiles("fixtures/test-client/*.h")
    add_extrafiles("fixtures/test-client/README.md", "fixtures/mcm/data/**")
    add_includedirs("tools/preview", "Depends/commonlibf4/lib/dearmoddingui-api/include")
    add_syslinks("d3d11", "dxgi")
    set_pcxxheader("Depends/commonlibf4/include/F4SE/Impl/PCH.h")

end)
end

task("package-release", function()
    set_menu {
        usage = "xmake package-release",
        description = "Build release component archives or one complete test bundle",
        options = {
            { "P", "project-root", "kv", nil, "Absolute project root" }
        }
    }

    on_run(function()
        import("core.base.option")
        import("core.project.config")
        config.load()
        import("utils.archive")

        local requested = option.get("project")
        if not requested or canonical_path(requested) ~= canonical_path(os.projectdir()) or
            canonical_path(os.workingdir()) ~= canonical_path(os.projectdir()) then
            raise("run from the DearModdingUI project root and name that absolute path with -P")
        end
        local variant = config.read("test-release") and "test" or "release"
        local package_version = product_version(config.read("release-identity"))
        local targets = { plugin_name, "DearModdingUI-MCM" }
        if variant == "test" then
            table.insert(targets, "dmui-test-client")
        end
        os.execv(
            os.programfile(),
            table.join({ "build", "-P", requested, "-y", "DearModdingUI-ABI2" }, targets)
        )

        local output_root = project_dir(path.join(".Build", variant, "F4SE", "Plugins"))
        local package_owner = project_dir(".Build/packages")
        local data_root = project_dir("data")
        local runtime_assets = table.join(
            os.files(project_dir("data/F4SE/Plugins/**")),
            os.files(project_dir("data/Interface/Translations/*.txt")))
        table.sort(runtime_assets)
        local components = { plugin_name, "DearModdingUI-MCM" }
        if variant == "test" then
            components = { plugin_name }
            for _, obsolete in ipairs({
                path.join(package_owner, "test", "DearModdingUI-MCM"),
                path.join(package_owner, "DearModdingUI-MCM-" .. package_version .. "-test.zip"),
                path.join(package_owner, "DearModdingUI-MCM-" .. package_version .. "-test.partial.zip")
            }) do
                if os.exists(obsolete) then
                    os.rm(obsolete)
                end
            end
        end
        for _, component in ipairs(components) do
            local folder = path.join(package_owner, variant, component)
            local zip = path.join(
                package_owner, component .. "-" .. package_version .. "-" .. variant .. ".zip")
            local partial = zip:gsub("%.zip$", ".partial.zip")
            if not path_is_within(folder, package_owner) or
                canonical_path(folder) == canonical_path(package_owner) then
                raise("package staging must remain inside the owned output directory")
            end
            if os.exists(folder) then
                os.rm(folder)
            end
            if os.exists(partial) then
                os.rm(partial)
            end
            local plugins = path.join(folder, "F4SE", "Plugins")
            os.mkdir(plugins)
            local packaged_targets = variant == "test" and targets or { component }
            for _, name in ipairs(packaged_targets) do
                os.cp(path.join(output_root, name .. ".dll"), plugins)
            end
            if component == plugin_name then
                os.mkdir(path.join(plugins, "DearModdingUI"))
                os.cp(path.join(output_root, "DearModdingUI", "DearModdingUI-ABI2.dll"),
                    path.join(plugins, "DearModdingUI") .. "/")
                if variant == "test" then
                    copy_mcm_fixture_data(folder, os)
                    local image_data = path.join(plugins, "dmui-test-client/images")
                    os.mkdir(image_data)
                    for _, name in ipairs({ "Tiles.png", "Tiles.dds" }) do
                        os.cp(project_dir(path.join("fixtures/images", name)), image_data)
                    end
                end
                for _, source in ipairs(runtime_assets) do
                    local extension = path.extension(source):lower()
                    local relative = path.relative(source, data_root)
                    local translation = extension == ".txt" and
                        path.filename(path.directory(source)) == "Translations"
                    local font_license = path.filename(source) == "OFL.txt" or path.filename(source) == "LICENSE"
                    if extension == ".ttf" or translation or font_license then
                        local destination = path.join(folder, relative)
                        os.mkdir(path.directory(destination))
                        os.cp(source, destination)
                    end
                end
            end
            if component ~= plugin_name or variant == "test" then
                os.cp(path.join(data_root, "Scripts"), folder)
            end
            local previous = os.cd(folder)
            local files = os.files("**")
            os.cd(previous)
            archive.archive(partial, files, { curdir = folder })
            if not os.isfile(partial) then
                raise("package archive was not produced: " .. partial)
            end
            os.mv(partial, zip)
            cprint("${color.success}%s", zip)
        end
    end)
end)
