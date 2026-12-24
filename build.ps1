# Builds Horizontal Jetpack and stages it in dist\HorizontalJetpack. With -Install, copies it into the Steam game (game must be closed).
param([switch]$Install)
$ErrorActionPreference = 'Stop'
$ue = 'C:\Modding\UE-5.6.1-CSS'
$name = 'HorizontalJetpack'
& "$ue\Engine\Build\BatchFiles\Build.bat" FactoryGameSteam Win64 Shipping "-project=$PSScriptRoot\project\HorizontalJetpackBuild.uproject" -WaitMutex
if ($LASTEXITCODE) { throw "build failed: $LASTEXITCODE" }

$dll = "FactoryGameSteam-$name-Win64-Shipping.dll"
$bin = "$PSScriptRoot\dist\$name\Binaries\Win64"
New-Item -ItemType Directory -Force $bin | Out-Null
Copy-Item "$PSScriptRoot\plugin\Binaries\Win64\$dll" $bin -Force
# The game loads mod modules of any build when the id is "SML" (Alpakit writes the same).
[ordered]@{ BuildId = 'SML'; Modules = @{ $name = $dll } } | ConvertTo-Json | Set-Content "$bin\FactoryGameSteam-Win64-Shipping.modules"
# SML is a dependency of the shipped plugin only; the build project does not contain it.
$p = Get-Content "$PSScriptRoot\plugin\$name.uplugin" -Raw | ConvertFrom-Json
$p.Plugins = @([ordered]@{ Name = 'SML'; Enabled = $true; SemVersion = '^3.12.1' }, [ordered]@{ Name = 'EnhancedInput'; Enabled = $true; BasePlugin = $true })
$p | ConvertTo-Json -Depth 6 | Set-Content "$PSScriptRoot\dist\$name\$name.uplugin"

if ($Install) {
  if (Get-Process FactoryGame* -ErrorAction SilentlyContinue) { throw 'Satisfactory is running; close it first.' }
  $mods = 'C:\Program Files (x86)\Steam\steamapps\common\Satisfactory\FactoryGame\Mods'
  Copy-Item "$PSScriptRoot\dist\$name" $mods -Recurse -Force
  "installed: $mods\$name"
}
Get-ChildItem "$PSScriptRoot\dist" -Recurse -File | Select-Object Length, FullName | Format-Table -AutoSize
