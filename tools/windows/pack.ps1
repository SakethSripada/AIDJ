# Puts the finished program into a folder that can be copied anywhere, and into a zip beside it.
#   tools/windows/pack.ps1 <build folder> <folder to make> [<folder of models>]
param (
    [Parameter (Mandatory)] [string] $build,
    [Parameter (Mandatory)] [string] $to,
    [string] $models
)
$ErrorActionPreference = 'Stop'

if (Test-Path $to) { Remove-Item -Recurse -Force $to }
New-Item -ItemType Directory $to | Out-Null

$built = Join-Path $build 'src/app/SpritzDJ_artefacts/Release'
foreach ($name in 'Spritz DJ.exe', 'spritz-dj-mcp.exe', 'Samples') { Copy-Item -Recurse (Join-Path $built $name) $to }
Get-ChildItem $built -Filter '*.dll' | Copy-Item -Destination $to
if ($models) { Copy-Item -Recurse $models (Join-Path $to 'Models') }

Compress-Archive -Force -Path $to -DestinationPath "$to.zip"
