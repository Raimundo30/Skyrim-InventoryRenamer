-- Based on the Arcane-Disenchanter-NG xmake.lua. Project lives in C:\Dev\Skyrim-InventoryRenamer
-- and uses CommonLibSSE-NG v19.0.0 at C:\Dev\Skyrim-lib\commonlibsse-ng-v19.0.0 (the Disenchanter stays on v16.12.0).

set_xmakever("3.0.0")

-- set project
set_project("InventoryRenamer")
set_version("1.2.1")
set_license("MIT")
set_languages("c++23")
set_optimize("faster")
set_warnings("allextra")

-- set allowed
set_allowedarchs("windows|x64")
set_allowedmodes("debug", "releasedbg")

-- set defaults
set_defaultarchs("windows|x64")
set_defaultmode("releasedbg")

-- add rules
add_rules("mode.debug", "mode.releasedbg")
add_rules("plugin.vsxmake.autoupdate")

-- These options must be set BEFORE includes(), and must match the Disenchanter's.
set_config("skyrim_se", true)
set_config("skyrim_ae", true)
set_config("skyrim_vr", false)
set_config("skse_xbyak", true)

-- shared copy, one level up from this project folder
includes("../Skyrim-lib/commonlibsse-ng-v19.0.0")

-- targets
target("InventoryRenamer")
    add_deps("commonlibsse-ng")

    -- add commonlibsse-ng plugin
    add_rules("commonlibsse-ng.plugin", {
        name = "InventoryRenamer",
        author = "Master"
    })

    -- add src files (this project uses src/, not source/ + include/)
    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_includedirs("src")
    set_pcxxheader("src/PCH.h")

    -- the text prompt uses plain Win32 calls (windows, edit box, stock font)
    add_syslinks("user32", "gdi32")

    -- copy build files to MODS or SKYRIM paths
    after_build(function(target)
        local copy = function(env, ext)
            for _, env in pairs(env:split(";")) do
                if os.exists(env) then
                    local plugins = path.join(env, ext, "SKSE/Plugins")
                    os.mkdir(plugins)
                    os.trycp(target:targetfile(), plugins)
                    os.trycp(target:symbolfile(), plugins)
                    -- default INI only if there isn't one yet, so your own key binding isn't overwritten
                    local ini = path.join(plugins, "InventoryRenamer.ini")
                    if not os.exists(ini) then
                        os.trycp("data/SKSE/Plugins/InventoryRenamer.ini", ini)
                    end
                end
            end
        end
        if os.getenv("SKYRIM_MODS_PATH") then
            copy(os.getenv("SKYRIM_MODS_PATH"), target:name())
        elseif os.getenv("SKYRIM_PATH") then
            copy(os.getenv("SKYRIM_PATH"), "Data")
        end
    end)
