param(
    [Parameter(Mandatory)][string]$Elf,
    [Parameter(Mandatory)][string]$BannerTool,
    [Parameter(Mandatory)][string]$MakeRom,
    [Parameter(Mandatory)][string]$Strip,
    [Parameter(Mandatory)][string]$ThreeDsxTool,
    [Parameter(Mandatory)][string]$Output
)

$ErrorActionPreference = 'Stop'
$elfPath = (Resolve-Path -LiteralPath $Elf).Path
New-Item -ItemType Directory -Path $Output -Force | Out-Null
$destination = (Resolve-Path -LiteralPath $Output).Path
$intermediate = Join-Path $destination 'intermedios'
New-Item -ItemType Directory -Path $intermediate -Force | Out-Null
$smdh = Join-Path $intermediate 'MegaManXtremeDS.smdh'
$banner = Join-Path $intermediate 'MegaManXtremeDS.bnr'
$stripped = Join-Path $intermediate 'MegaManXtremeDS.elf'

& $BannerTool makebanner -i "$PSScriptRoot/banner.png" -a "$PSScriptRoot/silencio.wav" -o $banner
if ($LASTEXITCODE -ne 0) { throw 'No se pudo crear el banner.' }
& $BannerTool makesmdh -s 'Mega Man Xtreme DS' -l 'Mega Man Xtreme con Randomizer para Nintendo 3DS' -p 'NazarR02' -i "$PSScriptRoot/icono.png" -o $smdh
if ($LASTEXITCODE -ne 0) { throw 'No se pudo crear el SMDH.' }
& $Strip -o $stripped $elfPath
if ($LASTEXITCODE -ne 0) { throw 'No se pudo preparar el ELF para el CIA.' }
& $MakeRom -f cia -o "$destination/MegaManXtremeDS.cia" -rsf "$PSScriptRoot/MegaManXtremeDS.rsf" -target t -exefslogo -elf $stripped -icon $smdh -banner $banner -major 0 -minor 1 -micro 0
if ($LASTEXITCODE -ne 0) { throw 'No se pudo crear el CIA.' }
& $ThreeDsxTool $elfPath "$destination/MegaManXtremeDS.3dsx" "--smdh=$smdh"
if ($LASTEXITCODE -ne 0) { throw 'No se pudo crear el 3DSX.' }
