#!/usr/bin/env python3
"""Writes KEEGOWatch.xcodeproj/project.pbxproj (the Apple Watch app of KEEGO).

A tiny generator so the project file stays small and readable, and so nobody has to edit an Xcode project by hand.
Run it from this folder:  python3 gen-project.py
"""
import hashlib
import os

NAME = "KEEGOWatch"
SOURCES = ["KEEGOWatchApp.swift", "CodeStore.swift", "ContentView.swift", "Totp.swift"]


def oid(label):
    return hashlib.md5(label.encode()).hexdigest()[:24].upper()


# object ids
PROJECT = oid("project")
TARGET = oid("target")
PRODUCT = oid("product")
GROUP_MAIN, GROUP_APP, GROUP_PRODUCTS = oid("g-main"), oid("g-app"), oid("g-products")
PH_SOURCES, PH_FRAMEWORKS, PH_RESOURCES = oid("ph-src"), oid("ph-fw"), oid("ph-res")
CL_PROJECT, CL_TARGET = oid("cl-project"), oid("cl-target")
CFG = {k: oid(k) for k in ("p-debug", "p-release", "t-debug", "t-release")}
ASSETS_REF, ASSETS_BUILD = oid("assets-ref"), oid("assets-build")
PLIST_REF = oid("plist-ref")
SRC_REF = {s: oid("ref-" + s) for s in SOURCES}
SRC_BUILD = {s: oid("build-" + s) for s in SOURCES}

target_settings = {
    "ASSETCATALOG_COMPILER_APPICON_NAME": "AppIcon",
    "ASSETCATALOG_COMPILER_GLOBAL_ACCENT_COLOR_NAME": "AccentColor",
    "CODE_SIGN_STYLE": "Automatic",
    "CURRENT_PROJECT_VERSION": "1",
    "ENABLE_PREVIEWS": "NO",
    "GENERATE_INFOPLIST_FILE": "NO",
    "INFOPLIST_FILE": "KEEGOWatch/Info.plist",
    "KEEGO_COMPANION_BUNDLE_ID": "com.richardlavallee.keego",
    "LD_RUNPATH_SEARCH_PATHS": '("$(inherited)", "@executable_path/Frameworks")',
    "MARKETING_VERSION": "2.8.1",
    "PRODUCT_BUNDLE_IDENTIFIER": "com.richardlavallee.keego.watchkitapp",
    "PRODUCT_NAME": '"$(TARGET_NAME)"',
    "SDKROOT": "watchos",
    "SUPPORTED_PLATFORMS": '"watchos watchsimulator"',
    "SWIFT_EMIT_LOC_STRINGS": "YES",
    "SWIFT_VERSION": "5.0",
    "TARGETED_DEVICE_FAMILY": "4",
    "WATCHOS_DEPLOYMENT_TARGET": "10.0",
}


def settings_block(d, indent="\t\t\t\t"):
    return "".join(f"{indent}{k} = {v};\n" for k, v in sorted(d.items()))


def cfg(idv, name, settings):
    return (f"\t\t{idv} /* {name} */ = {{\n\t\t\tisa = XCBuildConfiguration;\n\t\t\tbuildSettings = {{\n"
            f"{settings_block(settings)}\t\t\t}};\n\t\t\tname = {name};\n\t\t}};\n")


debug_t = dict(target_settings, SWIFT_OPTIMIZATION_LEVEL='"-Onone"', SWIFT_ACTIVE_COMPILER_FLAGS="DEBUG",
               DEBUG_INFORMATION_FORMAT="dwarf")
release_t = dict(target_settings, SWIFT_COMPILATION_MODE="wholemodule", SWIFT_OPTIMIZATION_LEVEL='"-O"',
                 DEBUG_INFORMATION_FORMAT='"dwarf-with-dsym"')
project_common = {"ALWAYS_SEARCH_USER_PATHS": "NO", "CLANG_ENABLE_MODULES": "YES", "SDKROOT": "watchos",
                  "WATCHOS_DEPLOYMENT_TARGET": "10.0"}

out = ["// !$*UTF8*$!\n{\n\tarchiveVersion = 1;\n\tclasses = {\n\t};\n\tobjectVersion = 56;\n\tobjects = {\n\n"]

out.append("/* Begin PBXBuildFile section */\n")
for s in SOURCES:
    out.append(f"\t\t{SRC_BUILD[s]} /* {s} in Sources */ = {{isa = PBXBuildFile; fileRef = {SRC_REF[s]} /* {s} */; }};\n")
out.append(f"\t\t{ASSETS_BUILD} /* Assets.xcassets in Resources */ = {{isa = PBXBuildFile; fileRef = {ASSETS_REF} /* Assets.xcassets */; }};\n")
out.append("/* End PBXBuildFile section */\n\n/* Begin PBXFileReference section */\n")
out.append(f"\t\t{PRODUCT} /* {NAME}.app */ = {{isa = PBXFileReference; explicitFileType = wrapper.application; includeInIndex = 0; path = {NAME}.app; sourceTree = BUILT_PRODUCTS_DIR; }};\n")
for s in SOURCES:
    out.append(f"\t\t{SRC_REF[s]} /* {s} */ = {{isa = PBXFileReference; lastKnownFileType = sourcecode.swift; path = {s}; sourceTree = \"<group>\"; }};\n")
out.append(f"\t\t{ASSETS_REF} /* Assets.xcassets */ = {{isa = PBXFileReference; lastKnownFileType = folder.assetcatalog; path = Assets.xcassets; sourceTree = \"<group>\"; }};\n")
out.append(f"\t\t{PLIST_REF} /* Info.plist */ = {{isa = PBXFileReference; lastKnownFileType = text.plist.xml; path = Info.plist; sourceTree = \"<group>\"; }};\n")
out.append("/* End PBXFileReference section */\n\n/* Begin PBXFrameworksBuildPhase section */\n")
out.append(f"\t\t{PH_FRAMEWORKS} /* Frameworks */ = {{\n\t\t\tisa = PBXFrameworksBuildPhase;\n\t\t\tbuildActionMask = 2147483647;\n\t\t\tfiles = (\n\t\t\t);\n\t\t\trunOnlyForDeploymentPostprocessing = 0;\n\t\t}};\n")
out.append("/* End PBXFrameworksBuildPhase section */\n\n/* Begin PBXGroup section */\n")
children = "".join(f"\t\t\t\t{SRC_REF[s]} /* {s} */,\n" for s in SOURCES)
out.append(f"\t\t{GROUP_MAIN} = {{\n\t\t\tisa = PBXGroup;\n\t\t\tchildren = (\n\t\t\t\t{GROUP_APP} /* {NAME} */,\n\t\t\t\t{GROUP_PRODUCTS} /* Products */,\n\t\t\t);\n\t\t\tsourceTree = \"<group>\";\n\t\t}};\n")
out.append(f"\t\t{GROUP_APP} /* {NAME} */ = {{\n\t\t\tisa = PBXGroup;\n\t\t\tchildren = (\n{children}\t\t\t\t{ASSETS_REF} /* Assets.xcassets */,\n\t\t\t\t{PLIST_REF} /* Info.plist */,\n\t\t\t);\n\t\t\tpath = {NAME};\n\t\t\tsourceTree = \"<group>\";\n\t\t}};\n")
out.append(f"\t\t{GROUP_PRODUCTS} /* Products */ = {{\n\t\t\tisa = PBXGroup;\n\t\t\tchildren = (\n\t\t\t\t{PRODUCT} /* {NAME}.app */,\n\t\t\t);\n\t\t\tname = Products;\n\t\t\tsourceTree = \"<group>\";\n\t\t}};\n")
out.append("/* End PBXGroup section */\n\n/* Begin PBXNativeTarget section */\n")
out.append(f"\t\t{TARGET} /* {NAME} */ = {{\n\t\t\tisa = PBXNativeTarget;\n\t\t\tbuildConfigurationList = {CL_TARGET} /* Build configuration list for PBXNativeTarget \"{NAME}\" */;\n\t\t\tbuildPhases = (\n\t\t\t\t{PH_SOURCES} /* Sources */,\n\t\t\t\t{PH_FRAMEWORKS} /* Frameworks */,\n\t\t\t\t{PH_RESOURCES} /* Resources */,\n\t\t\t);\n\t\t\tbuildRules = (\n\t\t\t);\n\t\t\tdependencies = (\n\t\t\t);\n\t\t\tname = {NAME};\n\t\t\tproductName = {NAME};\n\t\t\tproductReference = {PRODUCT} /* {NAME}.app */;\n\t\t\tproductType = \"com.apple.product-type.application\";\n\t\t}};\n")
out.append("/* End PBXNativeTarget section */\n\n/* Begin PBXProject section */\n")
out.append(f"\t\t{PROJECT} /* Project object */ = {{\n\t\t\tisa = PBXProject;\n\t\t\tattributes = {{\n\t\t\t\tBuildIndependentTargetsInParallel = 1;\n\t\t\t\tLastSwiftUpdateCheck = 1500;\n\t\t\t\tLastUpgradeCheck = 1500;\n\t\t\t}};\n\t\t\tbuildConfigurationList = {CL_PROJECT} /* Build configuration list for PBXProject \"{NAME}\" */;\n\t\t\tcompatibilityVersion = \"Xcode 14.0\";\n\t\t\tdevelopmentRegion = en;\n\t\t\thasScannedForEncodings = 0;\n\t\t\tknownRegions = (\n\t\t\t\ten,\n\t\t\t\tBase,\n\t\t\t);\n\t\t\tmainGroup = {GROUP_MAIN};\n\t\t\tproductRefGroup = {GROUP_PRODUCTS} /* Products */;\n\t\t\tprojectDirPath = \"\";\n\t\t\tprojectRoot = \"\";\n\t\t\ttargets = (\n\t\t\t\t{TARGET} /* {NAME} */,\n\t\t\t);\n\t\t}};\n")
out.append("/* End PBXProject section */\n\n/* Begin PBXResourcesBuildPhase section */\n")
out.append(f"\t\t{PH_RESOURCES} /* Resources */ = {{\n\t\t\tisa = PBXResourcesBuildPhase;\n\t\t\tbuildActionMask = 2147483647;\n\t\t\tfiles = (\n\t\t\t\t{ASSETS_BUILD} /* Assets.xcassets in Resources */,\n\t\t\t);\n\t\t\trunOnlyForDeploymentPostprocessing = 0;\n\t\t}};\n")
out.append("/* End PBXResourcesBuildPhase section */\n\n/* Begin PBXSourcesBuildPhase section */\n")
files = "".join(f"\t\t\t\t{SRC_BUILD[s]} /* {s} in Sources */,\n" for s in SOURCES)
out.append(f"\t\t{PH_SOURCES} /* Sources */ = {{\n\t\t\tisa = PBXSourcesBuildPhase;\n\t\t\tbuildActionMask = 2147483647;\n\t\t\tfiles = (\n{files}\t\t\t);\n\t\t\trunOnlyForDeploymentPostprocessing = 0;\n\t\t}};\n")
out.append("/* End PBXSourcesBuildPhase section */\n\n/* Begin XCBuildConfiguration section */\n")
out.append(cfg(CFG["p-debug"], "Debug", dict(project_common, ONLY_ACTIVE_ARCH="YES")))
out.append(cfg(CFG["p-release"], "Release", dict(project_common)))
out.append(cfg(CFG["t-debug"], "Debug", debug_t))
out.append(cfg(CFG["t-release"], "Release", release_t))
out.append("/* End XCBuildConfiguration section */\n\n/* Begin XCConfigurationList section */\n")
out.append(f"\t\t{CL_PROJECT} /* Build configuration list for PBXProject \"{NAME}\" */ = {{\n\t\t\tisa = XCConfigurationList;\n\t\t\tbuildConfigurations = (\n\t\t\t\t{CFG['p-debug']} /* Debug */,\n\t\t\t\t{CFG['p-release']} /* Release */,\n\t\t\t);\n\t\t\tdefaultConfigurationIsVisible = 0;\n\t\t\tdefaultConfigurationName = Release;\n\t\t}};\n")
out.append(f"\t\t{CL_TARGET} /* Build configuration list for PBXNativeTarget \"{NAME}\" */ = {{\n\t\t\tisa = XCConfigurationList;\n\t\t\tbuildConfigurations = (\n\t\t\t\t{CFG['t-debug']} /* Debug */,\n\t\t\t\t{CFG['t-release']} /* Release */,\n\t\t\t);\n\t\t\tdefaultConfigurationIsVisible = 0;\n\t\t\tdefaultConfigurationName = Release;\n\t\t}};\n")
out.append(f"/* End XCConfigurationList section */\n\t}};\n\trootObject = {PROJECT} /* Project object */;\n}}\n")

folder = os.path.join(os.path.dirname(os.path.abspath(__file__)), NAME + ".xcodeproj")
os.makedirs(folder, exist_ok=True)
with open(os.path.join(folder, "project.pbxproj"), "w", encoding="utf-8", newline="\n") as f:
    f.write("".join(out))
print("written", os.path.join(folder, "project.pbxproj"))
