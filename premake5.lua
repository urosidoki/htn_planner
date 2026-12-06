-- HTN
newoption {
    trigger = "sdk",
    description = "Generate HTNSDK: distributable framework, runtime bridge and translator only"
}
local sdk = _OPTIONS["sdk"] ~= nil
local windows = os.target() == "windows"
newoption {
    trigger = "test-matrix",
    description = "Build full regression suites in Debug/Release, each Plain/Instrumented"
}
local function ProjectLocation(inName)
    return sdk and ("build/sdk/" .. inName) or inName
end
newoption {
    trigger = "no-benchmark-allocations",
    description = "Compile HTNBenchmark without replacement new/delete allocation probes"
}
newoption {
    trigger = "generated-execution-profiling",
    description = "Enable coarse generated cold/warm execution diagnostics"
}

newoption {
    trigger = "profile-detailed-debugger",
    description = "Retain decomposition debugging in the optimized ProfileDetailed configuration"
}

newoption {
    trigger = "atom-diagnostics",
    description = "Enable HTNAtom owned-resource diagnostics in all generated projects (Profile; detailed in ProfileDetailed)"
}

newoption {
    trigger = "runtime-backtracking-support",
    value = "MODE",
    description = "Generate support for changing HTN backtracking mode at runtime",
    default = "disabled",
    allowed = {
        { "disabled", "Disable runtime-selectable backtracking support" },
        { "enabled", "Enable runtime-selectable backtracking support" }
    }
}

workspace(sdk and "HTNSDK" or "HTN")
    location(sdk and not windows and "build/sdk" or ".")
    startproject(sdk and "HTNTranslator" or (windows and "HTNEditor" or "HTNDemo"))
    architecture "x64"
    cdialect "C11"
    if sdk then
        if windows then
            configurations {
                "StaticDebugPlain", "StaticDebugInstrumented",
                "StaticReleasePlain", "StaticReleaseInstrumented",
                "DynamicDebugPlain", "DynamicDebugInstrumented",
                "DynamicReleasePlain", "DynamicReleaseInstrumented",
                "StaticReleaseProfileDetailedInstrumented", "DynamicReleaseProfileDetailedInstrumented"
            }
        else
            configurations { "DebugPlain", "DebugInstrumented", "ReleasePlain", "ReleaseInstrumented", "ReleaseProfileDetailedInstrumented" }
        end
    elseif _OPTIONS["test-matrix"] then
        configurations { "DebugPlain", "DebugInstrumented", "ReleasePlain", "ReleaseInstrumented" }
    else
        configurations { "Debug", "Profile", "ProfileDetailed", "Release" }
    end

    warnings "Extra"
    if windows then
        flags { "FatalWarnings" } -- Bundled Windows Premake beta2.
    else
        fatalwarnings { "All" }
    end

    if _OPTIONS["generated-execution-profiling"] then
        defines { "HTN_GENERATED_EXECUTION_PROFILING" }
    end

    -- HTN_VALIDATE_DOMAIN enables validating the domain during a decomposition
    -- HTN_DEBUG_DECOMPOSITION enables storing the state of each step of a decomposition for debug purposes

    filter "configurations:Debug"
        defines { "HTN_DEBUG", "HTN_ENABLE_LOGGING", "HTN_VALIDATE_DOMAIN", "HTN_DEBUG_DECOMPOSITION" }
        symbols "On"

    -- Representative profiling build. All fine-grained generated/runtime instrumentation
    -- is compiled out; the Domain Runner only measures whole decomposition wall time.
    filter "configurations:Profile"
        defines { "HTN_PROFILE" }
        if _OPTIONS["atom-diagnostics"] then
            defines { "HTN_MEMORY_ATOM_DIAGNOSTICS" }
        end
        runtime "Release"
        optimize "Full"
        symbols "On"

    -- Diagnostic profiling build. Same optimizer settings as Profile, but compile in
    -- the exhaustive hierarchical generated/runtime profiler used to locate hotspots.
    filter "configurations:ProfileDetailed"
        defines { "HTN_PROFILE", "HTN_PROFILE_DETAILED" }
        if _OPTIONS["profile-detailed-debugger"] then
            defines { "HTN_DEBUG_DECOMPOSITION", "HTN_ENABLE_LOGGING", "HTN_VALIDATE_DOMAIN" }
        end
        if _OPTIONS["atom-diagnostics"] then
            -- Explicit in generated projects too; HTNAtomC.h also keeps DETAILED -> base for consumers.
            defines { "HTN_MEMORY_ATOM_DIAGNOSTICS", "HTN_MEMORY_ATOM_DIAGNOSTICS_DETAILED" }
        end
        runtime "Release"
        optimize "Full"
        symbols "On"

    -- Shipping/runtime build. Domain structure and symbol validity are resolved by the
    -- loader/semantic/compiler pipeline. Logging, runtime validation and decomposition
    -- diagnostics remain Debug-only; Profile configurations compile them out as well.
    filter "configurations:Release"
        defines { "HTN_RELEASE" }
        runtime "Release"
        optimize "Full"

    if _OPTIONS["test-matrix"] and not sdk then
        for _, crt in ipairs { "Debug", "Release" } do
            for _, instrumentation in ipairs { "Plain", "Instrumented" } do
                filter ("configurations:" .. crt .. instrumentation)
                    runtime(crt)
                    optimize(crt == "Debug" and "Off" or "Full")
                    symbols "On"
                    defines { crt == "Debug" and "_DEBUG" or "NDEBUG" }
                    defines { crt == "Debug" and "HTN_DEBUG" or "HTN_RELEASE" }
                    if instrumentation == "Instrumented" then
                        defines { "HTN_ENABLE_LOGGING", "HTN_VALIDATE_DOMAIN", "HTN_DEBUG_DECOMPOSITION" }
                    end
            end
        end
    end

    if sdk then
        filter {}
        symbols "On"
        filter "configurations:*ReleaseProfileDetailedInstrumented"
            runtime "Release"
            optimize "Full"
            defines { "HTN_RELEASE", "NDEBUG", "HTN_PROFILE", "HTN_PROFILE_DETAILED",
                "HTN_GENERATED_EXECUTION_PROFILING", "HTN_ENABLE_LOGGING", "HTN_VALIDATE_DOMAIN", "HTN_DEBUG_DECOMPOSITION" }
        filter "configurations:StaticReleaseProfileDetailedInstrumented"
            staticruntime "On"
        filter "configurations:DynamicReleaseProfileDetailedInstrumented"
            staticruntime "Off"
        filter {}
        for _, linkage in ipairs(windows and { "Static", "Dynamic" } or { "" }) do
            for _, crt in ipairs { "Debug", "Release" } do
                for _, instrumentation in ipairs { "Plain", "Instrumented" } do
                    filter ("configurations:" .. linkage .. crt .. instrumentation)
                        if windows then staticruntime(linkage == "Static" and "On" or "Off") end
                        runtime(crt)
                        optimize(crt == "Debug" and "Off" or "Full")
                        defines { crt == "Debug" and "_DEBUG" or "NDEBUG" }
                        defines { crt == "Debug" and "HTN_DEBUG" or "HTN_RELEASE" }
                        if instrumentation == "Instrumented" then
                            defines { "HTN_ENABLE_LOGGING", "HTN_VALIDATE_DOMAIN", "HTN_DEBUG_DECOMPOSITION" }
                        end
                end
            end
        end
    end
    filter "system:windows"
        systemversion "latest"
    filter "system:linux"
        pic "On"
        buildoptions { "-pthread" }
        linkoptions { "-pthread" }
        links { "dl" }
    filter {}

outputdir = (sdk and "sdk/" or "") .. "%{cfg.buildcfg}-%{cfg.system}-%{cfg.architecture}"
local translatorCommand = '"%{wks.location}/bin/' .. outputdir .. '/HTNTranslator/HTNTranslator' .. (windows and '.exe' or '') .. '"'

-- Windows uses the bundled SDL distribution; Linux uses the system development package.
local function UseSDL()
    filter "system:windows"
        includedirs { "ThirdParty/SDL2/include" }
        libdirs { "ThirdParty/SDL2/lib/%{cfg.architecture}" }
        links { "SDL2", "SDL2main" }
        postbuildcommands { "{COPYFILE} %{wks.location}/ThirdParty/SDL2/lib/%{cfg.architecture}/SDL2.dll %{cfg.targetdir}" }
    filter "system:linux"
        buildoptions { "`pkg-config --cflags sdl2`" }
        linkoptions { "`pkg-config --libs sdl2`" }
    filter {}
end

-- HTN generated-domain build helpers. Keep these outside individual projects so
-- HTNDemo and HTNTest use exactly the same generation pipeline.
local function MakeHTNEntryPoint(inDomainPath)
    local domainName = path.getbasename(inDomainPath)
    local result = ""
    local makeUpper = true

    for i = 1, #domainName do
        local c = domainName:sub(i, i)
        if c == "_" or c == "-" or c == " " then
            makeUpper = true
        else
            if makeUpper then
                result = result .. c:upper()
                makeUpper = false
            else
                result = result .. c
            end
        end
    end

    return "Create" .. result .. "HTN"
end

local function GetHTNRootDomainFiles()
    local result = {}
    local domainFiles = os.matchfiles("Domains/**.domain")
    table.sort(domainFiles)

    for _, domainFile in ipairs(domainFiles) do
        local normalizedDomainFile = path.translate(domainFile, "/")

        -- Domains/Includes contains link-time modules, not independently executable planners.
        if not normalizedDomainFile:find("^Domains/Includes/") then
            table.insert(result, normalizedDomainFile)
        end
    end

    return result
end

local function GenerateHTNDomain(inDomainFile, inGeneratedDirectory, inEntryPoint, inOptions)
    local failFast = os.host() == "windows" and " || exit /b 1" or " || exit 1"
    local outputDirectory = windows and inGeneratedDirectory or (inGeneratedDirectory .. "/%{cfg.buildcfg}")
    local command = translatorCommand .. ' "%{wks.location}/' .. inDomainFile .. '" ' ..
        inEntryPoint .. ' "%{wks.location}/' .. outputDirectory .. '" ' .. (inOptions or '') .. failFast

    if windows then
        prebuildcommands { command }
    else
        -- Compile each generated C file with an explicit, unique object name.
        -- Premake's inferred names collide when one domain has several test variants.
        local generatedSource = outputDirectory .. "/" .. path.getbasename(inDomainFile) .. ".generated.c"
        local object = "%{cfg.objdir}/" .. inGeneratedDirectory:gsub("[^%w_]", "_") .. "_" .. path.getbasename(inDomainFile) .. ".o"
        local dependencies = object:gsub("%.o$", ".d")
        files { inDomainFile }
        filter ("files:" .. inDomainFile)
            buildcommands {
                "{MKDIR} %{cfg.objdir}", command,
                '$(CC) $(ALL_CFLAGS) $(FORCE_INCLUDE) -o "' .. object .. '" -MF "' .. dependencies .. '" -c "%{wks.location}/' .. generatedSource .. '"'
            }
            buildoutputs { object }
            buildinputs { "bin/" .. outputdir .. "/HTNTranslator/HTNTranslator", "%{prj.location}/Makefile",
                os.matchfiles("Domains/**.domain"), os.matchfiles("HTNFramework/src/**.h") }
        filter {}
    end
end

local function GenerateHTNDomains(inGeneratedDirectory)
    for _, normalizedDomainFile in ipairs(GetHTNRootDomainFiles()) do
        GenerateHTNDomain(normalizedDomainFile, inGeneratedDirectory, MakeHTNEntryPoint(normalizedDomainFile),
            (_OPTIONS["runtime-backtracking-support"] == "enabled" or
             normalizedDomainFile == "Domains/Test/builtin_selection.domain") and '--runtime-backtracking-support=enabled' or '')
    end
end

local function MakeHTNGeneratedSourceFiles(inGeneratedDirectory)
    local generatedFiles = {}
    if not windows then return generatedFiles end -- Custom build outputs are compiled by Make.

    for _, domainFile in ipairs(GetHTNRootDomainFiles()) do
        table.insert(
            generatedFiles,
            inGeneratedDirectory .. "/" .. path.getbasename(domainFile) .. ".generated.c")
    end

    return generatedFiles
end

-- HTNFramework
group "Runtime"
project "HTNFramework"
    location(ProjectLocation("HTNFramework"))
    kind "StaticLib"
    language "C++"
    cppdialect "C++20"

    targetdir ("bin/" .. outputdir .. "/%{prj.name}")
    objdir ("int/" .. outputdir .. "/%{prj.name}")

    pchheader "pch.h"
    pchsource "%{prj.name}/src/pch.cpp"
    forceincludes "pch.h"

    files { "%{prj.name}/src/**.cpp",
            "%{prj.name}/src/**.h",
            "%{prj.name}/src/**.inl",
            "%{prj.name}/**.natvis",
            -- Optick
            "ThirdParty/optick/src/**.cpp",
            "ThirdParty/optick/src/**.h" }

    if sdk then
        removefiles {
            "%{prj.name}/src/Domain/Tooling/**.cpp"
        }
    end

    includedirs { "%{prj.name}/src", "HTNFramework/src", "ThirdParty/optick/src" }

-- Optional reference integration. The Framework never depends on this library.
project "HTNIntegration"
    location(ProjectLocation("HTNIntegration"))
    kind "StaticLib"
    language "C++"
    cppdialect "C++20"
    targetdir ("bin/" .. outputdir .. "/%{prj.name}")
    objdir ("int/" .. outputdir .. "/%{prj.name}")
    files { "%{prj.name}/src/**.cpp", "%{prj.name}/src/**.h" }
    includedirs { "HTNIntegration/src", "HTNFramework/src", "ThirdParty/optick/src" }
    forceincludes "pch.h"
    links { "HTNFramework" }

-- Shared bridge used by generated-domain dynamic modules. The host supplies
-- the actual runtime functions once, so modules never duplicate framework state.
project "HTNRuntimeBridge"
    location(ProjectLocation("HTNRuntimeBridge"))
    kind "SharedLib"
    language "C++"
    cppdialect "C++20"

    targetdir ("bin/" .. outputdir .. (sdk and "/HTNRuntimeBridge" or "/HTNTest"))
    objdir ("int/" .. outputdir .. "/%{prj.name}")
    files { "%{prj.name}/src/**.cpp", "HTNFramework/src/Translator/HTNRuntimeBridge.h" }
    includedirs { "HTNFramework/src" }
    defines { "HTN_RUNTIME_BRIDGE_EXPORTS" }

if not sdk then
group "Tests/Fixtures"
local function AddGeneratedModuleProject(inName, inEntryPoint, inOutputDirectory, inABIVersion)
    project(inName)
        location(inName)
        kind "SharedLib"
        language "C++"
        cppdialect "C++20"

        targetdir ("bin/" .. outputdir .. "/HTNTest")
        objdir ("int/" .. outputdir .. "/%{prj.name}")
        if windows then files { inOutputDirectory .. "/backtracking_policy.generated.c" } end
        includedirs { "HTNFramework/src" }
        defines { "HTN_GENERATED_MODULE_EXPORTS" }
        if inABIVersion then
            defines { "HTN_GENERATED_PLANNER_ABI_VERSION=" .. inABIVersion }
        end
        links { "HTNRuntimeBridge" }
        dependson { "HTNTranslator" }
        GenerateHTNDomain("Domains/Test/backtracking_policy.domain", inOutputDirectory, inEntryPoint)
        filter "system:linux"
            runpathdirs { "$ORIGIN" }
        filter {}
end

AddGeneratedModuleProject("HTNTestDomainModule", "CreateBacktrackingPolicyModuleHTN", "HTNTestDomainModule/generated")
-- Exercise builtin debugger imports through the same DLL boundary as client domains.
project "HTNTestDomainModule"
    if windows then files { "HTNTestDomainModule/generated/builtin_selection_demo.generated.c" } end
    GenerateHTNDomain("Domains/Test/builtin_selection_demo.domain", "HTNTestDomainModule/generated", "CreateBuiltinSelectionModuleHTN", "--runtime-backtracking-support=enabled")

-- The previous plain ABI predates backtracking allocators. Reject before execution.
AddGeneratedModuleProject("HTNTestIncompatibleDomainModule", "CreateBacktrackingPolicyIncompatibleHTN", "HTNTestIncompatibleDomainModule/generated", "0x48540008u")

-- HTNDemo
group "Demos"
project "HTNDemo"
    location "HTNDemo"
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++20"

    targetdir ("bin/" .. outputdir .. "/%{prj.name}")
    objdir ("int/" .. outputdir .. "/%{prj.name}")

    files { "%{prj.name}/src/**.cpp",
            "%{prj.name}/src/**.h",
            MakeHTNGeneratedSourceFiles("%{prj.name}/generated"),
            "ThirdParty/optick/src/**.cpp",
            "ThirdParty/optick/src/**.h",
            "ThirdParty/imgui/imconfig.h",
            "ThirdParty/imgui/imgui.cpp",
            "ThirdParty/imgui/imgui.h",
            "ThirdParty/imgui/imgui_demo.cpp",
            "ThirdParty/imgui/imgui_draw.cpp",
            "ThirdParty/imgui/imgui_internal.h",
            "ThirdParty/imgui/imgui_tables.cpp",
            "ThirdParty/imgui/imgui_widgets.cpp",
            "ThirdParty/imgui/backends/imgui_impl_sdl2.h",
            "ThirdParty/imgui/backends/imgui_impl_sdl2.cpp",
            "ThirdParty/imgui/backends/imgui_impl_sdlrenderer2.h",
            "ThirdParty/imgui/backends/imgui_impl_sdlrenderer2.cpp" }

    includedirs { "HTNIntegration/src", "%{prj.name}/src", "HTNFramework/src", "ThirdParty/optick/src", "ThirdParty/imgui", "ThirdParty/imgui/backends" }

    links { "HTNIntegration", "HTNFramework" }
    UseSDL()
    dependson { "HTNTranslator" }

    -- Every root domain is a separate compilation unit. There is deliberately no
    -- generated unity source or global registry: hosts keep per-domain granularity.
    -- Adding/removing a root domain requires regenerating project files so the
    -- corresponding *.generated.c is added/removed from this target.
    GenerateHTNDomains("HTNDemo/generated")


-- Isolated reload playground. Only this project opts the reused NPC code into
-- explicit release/reattach; HTNDemo keeps its normal generated/static path.
group "Demos/HotReload"
project "HTNHotReloadDemoDomain"
    location "HTNHotReloadDemoDomain"
    kind "SharedLib"
    language "C++"
    cppdialect "C++20"
    targetname "WandererHTN"
    targetdir ("bin/" .. outputdir .. "/HTNHotReloadDemo")
    objdir ("int/" .. outputdir .. "/%{prj.name}")
    if windows then files { "HTNHotReloadDemo/generated/Wanderer.generated.c" } end
    includedirs { "HTNFramework/src" }
    defines { "HTN_GENERATED_MODULE_EXPORTS" }
    links { "HTNRuntimeBridge" }
    dependson { "HTNTranslator" }
    GenerateHTNDomain("Domains/Wanderer.domain", "HTNHotReloadDemo/generated", "CreateWandererHotReloadHTN")
    filter "system:linux"
        runpathdirs { "$ORIGIN" }
    filter {}

project "HTNHotReloadInvalidDomain"
    location "HTNHotReloadInvalidDomain"
    kind "SharedLib"
    language "C++"
    cppdialect "C++20"
    targetname "InvalidFactNamesHTN"
    targetdir ("bin/" .. outputdir .. "/HTNHotReloadDemo")
    objdir ("int/" .. outputdir .. "/%{prj.name}")
    files { windows and "HTNHotReloadDemo/generated/Wanderer.generated.c" or "HTNHotReloadDemo/generated/%{cfg.buildcfg}/Wanderer.generated.c",
            "HTNHotReloadDemo/Validation/InvalidFactNames.cpp" }
    includedirs { "HTNFramework/src" }
    defines { "HTN_GENERATED_MODULE_EXPORTS", "CreateWandererHotReloadHTN_GetDefinition=GetValidWandererDefinition" }
    links { "HTNRuntimeBridge" }
    dependson { "HTNHotReloadDemoDomain" }

project "HTNHotReloadDemo"
    location "HTNHotReloadDemo"
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++20"
    targetdir ("bin/" .. outputdir .. "/%{prj.name}")
    objdir ("int/" .. outputdir .. "/%{prj.name}")
    debugdir "%{wks.location}"
    defines { "HTN_HOT_RELOAD_DEMO", 'HTN_HOT_RELOAD_CONFIGURATION="%{cfg.buildcfg}"' }
    files { "HTNHotReloadDemo/src/**.cpp", "HTNHotReloadDemo/src/**.h", "HTNHotReloadDemo/CompileDomain.cmd", "HTNHotReloadDemo/CompileDomain.sh",
            "HTNDemo/src/AI/AIHTNDemoWandererAgent.cpp", "HTNDemo/src/AI/AIHTNDemoWanderer.cpp",
            "HTNDemo/src/AI/AIHTNDemoPathfinder.cpp", "HTNDemo/src/AI/AIHTNDemoGridTerrainDaemon.cpp",
            "HTNDemo/src/World/**.cpp", "HTNDemo/src/UI/HTNNPCSimulationPanel.cpp",
            "HTNDemo/src/UI/HTNGeneratedImGuiHelpers.cpp",
            "ThirdParty/imgui/imgui.cpp", "ThirdParty/imgui/imgui_draw.cpp",
            "ThirdParty/imgui/imgui_tables.cpp", "ThirdParty/imgui/imgui_widgets.cpp",
            "ThirdParty/imgui/misc/cpp/imgui_stdlib.cpp",
            "ThirdParty/imgui/backends/imgui_impl_sdl2.cpp", "ThirdParty/imgui/backends/imgui_impl_sdlrenderer2.cpp" }
    includedirs { "HTNIntegration/src", "HTNHotReloadDemo/src", "HTNDemo/src", "HTNFramework/src",
                  "ThirdParty/optick/src", "ThirdParty/imgui" }
    links { "HTNIntegration", "HTNFramework" }
    UseSDL()
    dependson { "HTNHotReloadDemoDomain", "HTNRuntimeBridge", "HTNTranslator", "HTNHotReloadInvalidDomain" }
    filter "system:windows"
    postbuildcommands {
        "{COPYFILE} %{wks.location}/bin/" .. outputdir .. "/HTNTest/HTNRuntimeBridge.dll %{cfg.targetdir}",
        "{COPYFILE} %{wks.location}/bin/" .. outputdir .. "/HTNTest/HTNRuntimeBridge.lib %{cfg.targetdir}"
    }
    filter "system:linux"
        postbuildcommands { "{COPYFILE} %{wks.location}/bin/" .. outputdir .. "/HTNTest/libHTNRuntimeBridge.so %{cfg.targetdir}" }
    filter {}

-- HTNEditor
group "Tools"
-- The editor remains experimental on Windows; its Linux port is deferred.
if windows then
project "HTNEditor"
    location "HTNEditor"
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++20"

    targetdir ("bin/" .. outputdir .. "/%{prj.name}")
    objdir ("int/" .. outputdir .. "/%{prj.name}")

    files { "%{prj.name}/src/**.cpp",
            "%{prj.name}/src/**.h",
            "ThirdParty/imgui/imconfig.h",
            "ThirdParty/imgui/imgui.cpp",
            "ThirdParty/imgui/imgui.h",
            "ThirdParty/imgui/imgui_draw.cpp",
            "ThirdParty/imgui/imgui_tables.cpp",
            "ThirdParty/imgui/imgui_widgets.cpp",
            "ThirdParty/imgui/misc/cpp/imgui_stdlib.cpp",
            "ThirdParty/imgui/misc/cpp/imgui_stdlib.h",
            "ThirdParty/imgui/backends/imgui_impl_sdl2.h",
            "ThirdParty/imgui/backends/imgui_impl_sdl2.cpp",
            "ThirdParty/imgui/backends/imgui_impl_sdlrenderer2.h",
            "ThirdParty/imgui/backends/imgui_impl_sdlrenderer2.cpp" }

    includedirs { "%{prj.name}/src", "HTNFramework/src", "ThirdParty/optick/src",
                  "ThirdParty/imgui", "ThirdParty/imgui/backends" }

    links { "HTNFramework" }
    UseSDL()
    filter "system:windows"
        links { "Comdlg32" }
    filter {}

end -- Windows-only experimental editor.

-- HTNLanguageServer
project "HTNLanguageServer"
    location "HTNLanguageServer"
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++20"

    targetdir ("bin/" .. outputdir .. "/%{prj.name}")
    objdir ("int/" .. outputdir .. "/%{prj.name}")

    files { "%{prj.name}/src/**.cpp",
            "%{prj.name}/src/**.h" }

    includedirs { "%{prj.name}/src", "HTNFramework/src", "ThirdParty/optick/src" }

    links { "HTNFramework" }

end -- Full solution's fixtures, debugger, demos and authoring tools.

-- HTNTranslator
group "Tools"
project "HTNTranslator"
    location(ProjectLocation("HTNTranslator"))
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++20"

    targetdir ("bin/" .. outputdir .. "/%{prj.name}")
    objdir ("int/" .. outputdir .. "/%{prj.name}")

    files { "%{prj.name}/src/**.cpp",
            "%{prj.name}/src/**.h" }

    includedirs { "%{prj.name}/src", "HTNFramework/src", "ThirdParty/optick/src" }

    links { "HTNFramework" }

-- HTNBenchmark
if not sdk then
group "Benchmarks"
project "HTNBenchmark"
    location "HTNBenchmark"
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++20"

    if not _OPTIONS["no-benchmark-allocations"] then
        defines { "HTN_BENCHMARK_ALLOCATIONS" }
    end

    targetdir ("bin/" .. outputdir .. "/%{prj.name}")
    objdir ("int/" .. outputdir .. "/%{prj.name}")

    files { "%{prj.name}/src/**.cpp",
            "%{prj.name}/src/**.h",
            MakeHTNGeneratedSourceFiles("%{prj.name}/generated") }

    files { "HTNBenchmark/src/**.inl" }

    includedirs { "HTNIntegration/src", "%{prj.name}/src", "HTNFramework/src" }

    links { "HTNIntegration", "HTNFramework" }
    dependson { "HTNTranslator" }
    GenerateHTNDomains("HTNBenchmark/generated")

-- HTNTest
group "Tests"
    project "HTNTest"
    location "HTNTest"
    kind "ConsoleApp"
    language "C++"
    cppdialect "C++20"

    targetdir ("bin/" .. outputdir .. "/%{prj.name}")
    objdir ("int/" .. outputdir .. "/%{prj.name}")

    files { "%{prj.name}/src/**.cpp",
            "%{prj.name}/src/**.h",
            MakeHTNGeneratedSourceFiles("%{prj.name}/generated"),
            windows and {
                "%{prj.name}/generated/fact_retry_fixed/fact_retry.generated.c",
                "%{prj.name}/generated/backtracking_policy_overflow/backtracking_policy.generated.c",
                "%{prj.name}/generated/backtracking_policy_fixed_small/backtracking_policy.generated.c",
                "%{prj.name}/generated/backtracking_policy_fixed_enough/backtracking_policy.generated.c",
                "%{prj.name}/generated/instrumentation_none/runtime_lists.generated.c",
                "%{prj.name}/generated/instrumentation_none/instance_allocator.generated.c",
                "%{prj.name}/generated/instrumentation_none/backtracking_allocator.generated.c",
                "%{prj.name}/generated/instance_allocator_overflow/instance_allocator.generated.c",
                "%{prj.name}/generated/instrumentation_none/negative_literals.generated.c",
                "%{prj.name}/generated/instrumentation_none/builtin_namespace.generated.c",
                "%{prj.name}/generated/instrumentation_none/builtin_selection.generated.c",
                "%{prj.name}/generated/instrumentation_none/recursion_dispatch.generated.c",
                "%{prj.name}/generated/instrumentation_none/shared_implementations.generated.c" } or {},
            -- Optick
            "ThirdParty/optick/src/**.cpp",
            "ThirdParty/optick/src/**.h" }

    includedirs { "HTNIntegration/src", "%{prj.name}/src", "HTNFramework/src", "ThirdParty/optick/src", "ThirdParty/imgui" }

    links { "HTNIntegration", "HTNFramework" }
    dependson { "HTNTranslator", "HTNTestDomainModule", "HTNTestIncompatibleDomainModule" }
    defines { windows and 'HTN_TEST_GENERATED_DIRECTORY="HTNTest/generated"' or
        'HTN_TEST_GENERATED_DIRECTORY="HTNTest/generated/%{cfg.buildcfg}"' }
    filter "system:not windows"
        links { "dl" }
    filter {}
    GenerateHTNDomains("HTNTest/generated")
    for _, domain in ipairs { "runtime_lists", "recursion_dispatch", "shared_implementations", "negative_literals", "instance_allocator", "backtracking_allocator", "builtin_namespace", "builtin_selection" } do
        GenerateHTNDomain("Domains/Test/" .. domain .. ".domain", "HTNTest/generated/instrumentation_none",
            MakeHTNEntryPoint(domain):gsub("HTN$", "NoneHTN"), "--instrumentation=none" ..
                (domain == "builtin_selection" and " --runtime-backtracking-support=enabled" or ""))
    end
    local runtimeSupport = _OPTIONS["runtime-backtracking-support"] == "enabled" and " --runtime-backtracking-support=enabled" or ""
    GenerateHTNDomain("Domains/Test/fact_retry.domain", "HTNTest/generated/fact_retry_fixed",
        "CreateFactRetryFixedHTN", "--backtracking-policy=fixed-capacity --backtracking-capacity=32" .. runtimeSupport)
    GenerateHTNDomain("Domains/Test/instance_allocator.domain", "HTNTest/generated/instance_allocator_overflow",
        "CreateInstanceAllocatorOverflowHTN", "--backtracking-policy=fixed-with-overflow --backtracking-capacity=2 --runtime-backtracking-support=enabled")
    GenerateHTNDomain("Domains/Test/backtracking_policy.domain", "HTNTest/generated/backtracking_policy_overflow",
        "CreateBacktrackingPolicyOverflowHTN", "--backtracking-policy=fixed-with-overflow --backtracking-capacity=2" .. runtimeSupport)
    GenerateHTNDomain("Domains/Test/backtracking_policy.domain", "HTNTest/generated/backtracking_policy_fixed_small",
        "CreateBacktrackingPolicyFixedSmallHTN", "--backtracking-policy=fixed-capacity --backtracking-capacity=2" .. runtimeSupport)
    GenerateHTNDomain("Domains/Test/backtracking_policy.domain", "HTNTest/generated/backtracking_policy_fixed_enough",
        "CreateBacktrackingPolicyFixedEnoughHTN", "--backtracking-policy=fixed-capacity --backtracking-capacity=3" .. runtimeSupport)

    if not windows then
        links { "gtest_main", "gtest" }
    elseif _OPTIONS["test-matrix"] then
        -- The NuGet targets select their CRT by the exact configuration name
        -- "Debug"; map custom matrix configurations to the correct binaries.
        local gtest = "packages/Microsoft.googletest.v140.windesktop.msvcstl.static.rt-dyn.1.8.1.7"
        includedirs { gtest .. "/build/native/include" }
        filter "configurations:Debug*"
            libdirs { gtest .. "/lib/native/v140/windesktop/msvcstl/static/rt-dyn/x64/Debug" }
            links { "gtestd", "gtest_maind" }
        filter "configurations:Release*"
            libdirs { gtest .. "/lib/native/v140/windesktop/msvcstl/static/rt-dyn/x64/Release" }
            links { "gtest", "gtest_main" }
        filter {}
    else
        nuget { "Microsoft.googletest.v140.windesktop.msvcstl.static.rt-dyn:1.8.1.7" }
    end
end -- Full solution's benchmarks and tests.
group ""
