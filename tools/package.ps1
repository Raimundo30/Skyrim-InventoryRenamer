# Builds the Nexus release zip (FOMOD installer: Core + optional MCM) from the current build.
# Usage, from the project root:  .\tools\package.ps1 -SourceUrl https://github.com/<you>/<repo>
param(
	[Parameter(Mandatory = $true)][string]$SourceUrl
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$version = ([regex]::Match((Get-Content "$root\xmake.lua" -Raw), 'set_version\("([^"]+)"\)')).Groups[1].Value
$dll = "$root\build\windows\x64\releasedbg\InventoryRenamer.dll"
if (-not (Test-Path $dll)) { throw "Build first: $dll not found" }

$stage = Join-Path ([IO.Path]::GetTempPath()) "InventoryRenamer-package"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
$core = "$stage\00 Core\SKSE\Plugins"
$docs = "$core\InventoryRenamer"
$mcm = "$stage\01 MCM"
New-Item -ItemType Directory -Force $docs, "$mcm\MCM\Config\InventoryRenamer", "$stage\fomod" | Out-Null

Copy-Item $dll, "$root\data\SKSE\Plugins\InventoryRenamer.ini" $core
Copy-Item "$root\LICENSE" "$docs\LICENSE.txt"
Copy-Item "$root\EXCEPTIONS.md", "$root\THIRD-PARTY-NOTICES.md" $docs
Set-Content "$docs\SOURCE.txt" -Encoding utf8 -Value @"
Inventory Renamer $version is free software under the GNU GPL v3.0 or later, with the
additional permissions in EXCEPTIONS.md. See LICENSE.txt and THIRD-PARTY-NOTICES.md.

Source code for this version: $SourceUrl (tag v$version)
"@
Copy-Item "$root\data\InventoryRenamer.esp" $mcm
Copy-Item "$root\data\MCM\Config\InventoryRenamer\*" "$mcm\MCM\Config\InventoryRenamer"

Set-Content "$stage\fomod\info.xml" -Encoding utf8 -Value @"
<?xml version="1.0" encoding="UTF-8"?>
<fomod>
	<Name>Inventory Renamer</Name>
	<Author>Raimundo30</Author>
	<Version>$version</Version>
	<Website>$SourceUrl</Website>
	<Description>Rename the highlighted inventory item with a hotkey or a controller button. Works with SkyUI and the vanilla inventory.</Description>
	<Groups>
		<element>User Interface</element>
	</Groups>
</fomod>
"@
Set-Content "$stage\fomod\ModuleConfig.xml" -Encoding utf8 -Value @'
<?xml version="1.0" encoding="UTF-8"?>
<config xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" xsi:noNamespaceSchemaLocation="http://qconsulting.ca/fo3/ModConfig5.0.xsd">
	<moduleName>Inventory Renamer</moduleName>
	<requiredInstallFiles>
		<folder source="00 Core" destination="" priority="0" />
	</requiredInstallFiles>
	<installSteps order="Explicit">
		<installStep name="Options">
			<optionalFileGroups order="Explicit">
				<group name="Settings menu" type="SelectAny">
					<plugins order="Explicit">
						<plugin name="MCM page">
							<description>A settings page in the Mod Configuration menu (key, controller button, what can be renamed, name length, hint, debug log). Needs SkyUI and MCM Helper. Adds InventoryRenamer.esp (light plugin, no load-order slot). Without it, change the settings in Data\SKSE\Plugins\InventoryRenamer.ini.</description>
							<files>
								<folder source="01 MCM" destination="" priority="0" />
							</files>
							<typeDescriptor>
								<dependencyType>
									<defaultType name="Optional" />
									<patterns>
										<pattern>
											<dependencies operator="And">
												<fileDependency file="SkyUI_SE.esp" state="Active" />
												<fileDependency file="MCMHelper.esp" state="Active" />
											</dependencies>
											<type name="Recommended" />
										</pattern>
									</patterns>
								</dependencyType>
							</typeDescriptor>
						</plugin>
					</plugins>
				</group>
			</optionalFileGroups>
		</installStep>
	</installSteps>
</config>
'@
[xml](Get-Content "$stage\fomod\info.xml" -Raw) | Out-Null
[xml](Get-Content "$stage\fomod\ModuleConfig.xml" -Raw) | Out-Null

$zip = "$root\InventoryRenamer-$version.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path "$stage\*" -DestinationPath $zip
Remove-Item $stage -Recurse -Force
Write-Output "Wrote $zip"
