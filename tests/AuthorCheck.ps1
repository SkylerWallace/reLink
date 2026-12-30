[CmdletBinding()]
param([Parameter(Mandatory)] [string] $Directory)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$root=Split-Path $PSScriptRoot -Parent
$work=(New-Item -ItemType Directory -Path $Directory).FullName
$kit="$work\Author Kit"
$zip="$work\AuthorKit.zip"
$null=& "$root\tools\Build-AuthorKit.ps1" -OutputFile $zip
[IO.Compression.ZipFile]::ExtractToDirectory($zip,$kit)
if (!(Test-Path -LiteralPath "$kit\docs\ReunionClients.md")) { throw "Missing legacy Blueprint guide" }
foreach ($doc in 'sdk\SettingsPage.h','sdk\DualMode.h','sdk\DualMode.hpp','sdk\OverlayInput.h','sdk\OverlayUI.h','sdk\Overlay.hpp','sdk\ImGuiOverlay.hpp','docs\NativeIcons.md','docs\NativeIcons.json','docs\IconBrowser.html','docs\Porting.md','examples\SettingControls\reLink.json','examples\RFSettings\reLink.json','examples\OptionalClient\OptionalClient.cpp') {
    if (!(Test-Path -LiteralPath "$kit\$doc" -PathType Leaf)) { throw "Missing porting resource $doc" }
}
$gallery=[IO.File]::ReadAllText("$kit\docs\IconBrowser.html")
if (!$gallery.Contains("const sheet=''") -or $gallery.Contains('iVBORw0KGgo') -or
    [regex]::Matches($gallery,'"key": "native:').Count -ne 1192) {
    throw 'Unexpected bundled artwork or missing icon keys'
}
$checker="$kit\reLinkCheck.exe"
$new="$kit\tools\New-Mod.ps1"
$env:LOCALAPPDATA="$work\Unused"
function Expect-Result([string[]] $Inputs,[int] $Code=0,[string] $Contains='') {
    # Windows PowerShell wraps redirected stderr in nonterminating errors.
    $ErrorActionPreference='Continue'
    # Keep diagnostic text intact even when a long fixture path fills the console width.
    $actual=(& $checker @Inputs 2>&1 | Out-String -Width 4096)
    if ($LASTEXITCODE -ne $Code -or !$actual.Contains($Contains)) {
        throw "Unexpected checker result $LASTEXITCODE for $Inputs, expected $Code $Contains. $actual"
    }
}
function Write-Fixture([string] $Path,[string] $Text) {
    [IO.File]::WriteAllText($Path,$Text)
}
$examples=Get-ChildItem "$root\examples" -Recurse -File | Where-Object Name -Match '(^|\.)reLink\.json$|^settings\.json$'
Expect-Result $examples.FullName 0 'RF_ApplySettings'
$shipped=Get-ChildItem "$kit\examples" -Recurse -File | Where-Object Name -Match '(^|\.)reLink\.json$|^settings\.json$'
Expect-Result $shipped.FullName 0 'RF_ApplySettings'
Expect-Result @('--help') 0 'Usage'
foreach ($kind in 'Settings','Ini','Json','Native','Blueprint','Archive','OptionalASI','OptionalDLL','ManagedNative') {
    $dir="$work\$kind"
    $null=& $new -Template $kind -Id "test.$kind" -Name "Test $kind" -Destination $dir
    Expect-Result @($dir) 0 "test.$($kind.ToLowerInvariant())"
    if ($kind -in 'Native','Blueprint','Archive') { Expect-Result @('--package',$dir) 1 }
}
foreach ($pair in @{'OptionalASI'='OptionalClient.cpp';'OptionalDLL'='OptionalSettings.h'}.GetEnumerator()) {
    $dir=Join-Path $work $pair.Key
    $code=Get-Content -LiteralPath (Join-Path $dir $pair.Value) -Raw
    $manifest=Get-Content -LiteralPath "$dir\reLink.json" -Raw | ConvertFrom-Json
    if ($manifest.PSObject.Properties['management'] -or !$code.Contains('"'+$manifest.id+'"')) {
        throw 'Optional starters must leave startup to the existing loader and use the requested ID.'
    }
    Expect-Result @('--package',$dir)
}
Expect-Result @('--package',"$work\ManagedNative") 1 'reLinkPlugin.dll'
if (!(Select-String -LiteralPath "$work\ManagedNative\ManagedClient.cpp" -SimpleMatch 'RF_PLUGIN("test.managednative"' -Quiet)) {
    throw 'Managed native ID mismatch'
}
if (!(Select-String -LiteralPath "$work\Native\LiveClient.cpp" -SimpleMatch 'RF_PLUGIN("test.native"' -Quiet)) {
    throw 'Native starter ID mismatch'
}
$null=& $new -Pak 'Name_P.pak' -Name 'Display Name' -Destination "$work\Files"
$sidecar="$work\Files\Name_P.reLink.json"
Expect-Result @('--package',$sidecar) 1 'Name_P.pak'
Expect-Result @("$work\Files") 1 'Name_P.reLink.json'
Expect-Result @('--package',"$work\Blueprint") 1 'Blueprint.uplugin'
Write-Fixture "$work\Files\Name_P.pak" 'inert'
Expect-Result @('--package',$sidecar)
Write-Fixture "$work\Files\Name_P.utoc" 'inert'
Expect-Result @('--package',$sidecar) 1 '.ucas'
Write-Fixture "$work\Files\Name_P.ucas" 'inert'
Expect-Result @('--package',$sidecar)
Write-Fixture $sidecar '{"icon":"native:U_MoogleCapture_Icon_MoogleYellowSurprised"}'
Expect-Result @($sidecar)
Write-Fixture $sidecar '{"icon":"native:MissingSprite"}'
Expect-Result @($sidecar) 1 'unknown native icon'
Write-Fixture $sidecar '{"settings":[]}'
Expect-Result @($sidecar) 1 'metadata'

$null=New-Item -ItemType Directory "$work\Dual"
Write-Fixture "$work\Dual\D3DCompiler_43.dll" 'inert'
$dual='{"schema":2,"name":"Dual","id":"test.dual","management":{"type":"native","adapter":"dualMode","phase":"preMount","binary":"D3DCompiler_43.dll"}}'
Write-Fixture "$work\Dual\reLink.json" $dual
Expect-Result @('--package',"$work\Dual")
Write-Fixture "$work\Dual\reLink.json" ($dual.Replace('"binary":','"autoStart":true,"binary":'))
Expect-Result @('--package',"$work\Dual")
Write-Fixture "$work\Dual\reLink.json" ($dual.Replace('"binary":','"autoStart":"yes","binary":'))
Expect-Result @('--package',"$work\Dual") 1
foreach ($bad in '../test.dll','sub/test.dll','C:test.dll','CON.dll','other.asi','bad..dll') {
    Write-Fixture "$work\Dual\reLink.json" ($dual.Replace('D3DCompiler_43.dll',$bad))
    Expect-Result @('--package',"$work\Dual") 1
}
[void](New-Item -ItemType Directory -Path "$work\Attach")
$load = $dual.Replace('dualMode','loadLibrary').Replace('D3DCompiler_43.dll','Example.dll')
Write-Fixture "$work\Attach\reLink.json" $load
Expect-Result @('--package',"$work\Attach") 1
Write-Fixture "$work\Attach\Example.dll" 'inert'
Expect-Result @('--package',"$work\Attach")
foreach ($invalid in @(
    $load.Replace('preMount','gameReady'),
    $load.Replace('"phase":"preMount",',''),
    $load.Replace('"binary":','"hot":true,"binary":'),
    $load.Replace('Example.dll','../Example.dll'),
    $load.Replace('Example.dll','CON.dll'),
    $load.Replace(',"binary":"Example.dll"',''),
    $load.Replace('loadLibrary','unknownAdapter')
)) {
    Write-Fixture "$work\Attach\reLink.json" $invalid
    Expect-Result @('--package',"$work\Attach") 1
}
Write-Fixture "$work\Native\reLinkPlugin.dll" 'inert'
Expect-Result @('--package',"$work\Native")
Write-Fixture "$work\Native\reLink.state.json" '{}'
Expect-Result @('--package',"$work\Native") 1 'player state'
$null=New-Item -ItemType Directory "$work\Archive\Packages","$work\Blueprint\Content\Paks\WindowsNoEditor"
Write-Fixture "$work\Archive\Packages\a.pak" 'inert'
Expect-Result @('--package',"$work\Archive")
Write-Fixture "$work\Blueprint\Blueprint.uplugin" '{}'
foreach ($ext in 'pak','utoc','ucas') { Write-Fixture "$work\Blueprint\Content\Paks\WindowsNoEditor\a.$ext" 'inert' }
Expect-Result @('--package',"$work\Blueprint") 0 'ShowHints  Boolean'
Expect-Result @("$work\Settings","$work\Settings") 1 'duplicate mod ID'
$ini="$work\Ini\Camera.ini"
Write-Fixture $ini "[Camera]$([Environment]::NewLine)zoom=20"
Expect-Result @("$work\Ini") 1 'Camera.ini'
Expect-Result @("$work\Ini") 1 'INI value 20'
Expect-Result @('--explain',"$work\Json") 0 'No file supplied'
Write-Fixture "$work\Json\HUD.json" '{"display":{"Hints":true},"accent":"Blue"}'
Expect-Result @("$work\Json") 0 'Missing key'
Expect-Result @('--explain',"$work\Json") 0 'sample=Blue'
Write-Fixture "$work\Json\HUD.json" '{}'
Expect-Result @("$work\Json") 0 'Missing section'
Write-Fixture $ini "[Camera]$([Environment]::NewLine)GuideEnabled=1"
Expect-Result @("$work\Ini") 0 'Missing key'
Expect-Result @('--explain',"$work\Ini") 0 '[Camera] Guide'
Expect-Result @('--explain',"$kit\examples\FirstSetting") 0 'sample=On | default=On | restart'
Expect-Result @('--explain',"$kit\examples\QuickHUD") 0 'sample=Off'
Expect-Result @('--explain',"$kit\examples\QuickCamera") 0 'sample=6'
Write-Fixture $ini "[Camera]$([Environment]::NewLine)zoom=6"
$before=[Convert]::ToBase64String([IO.File]::ReadAllBytes($ini))
Expect-Result @('--package',"$work\Ini")
$refused=$false
try { $null=& $new -Template Ini -Id 'other' -Name 'Other' -Destination "$work\Ini" } catch { $refused=$true }
if (!$refused -or [Convert]::ToBase64String([IO.File]::ReadAllBytes($ini)) -ne $before) { throw 'Unexpected template overwrite' }
Expect-Result @("$work\Ini") 0 'test.ini'
$manifest="$work\Settings\reLink.json"
foreach ($bad in '{"id":"a","settings":[{"id":"k","default":0,"min":1,"max":2}]}',
                 '{"id":"a","settings":[{"id":"k","default":true,"aply":"live"}]}',
                 '{"id":"a","settings":[{"id":"k","default":true},{"id":"k","default":false}]}',
                 '{"id":"a","config":{"file":"../a.json"},"settings":[{"id":"k","default":true}]}') {
    Write-Fixture $manifest $bad
    Expect-Result @($manifest) 1 'settings['
}
Write-Fixture $manifest '{"id":"a","settings":[{"id":"FOV","default":90,"min":60,"max":120}]}'
Expect-Result @($manifest) 1 '60 intervals'
Expect-Result @($manifest) 1 '"control": "slider"'
Write-Fixture $manifest '{"id":"a","config":{"file":"settings.json"},"settings":[{"id":"t","default":true}]}'
Expect-Result @($manifest) 1 'settings.json is reserved'
Write-Fixture $manifest 'bad'
Expect-Result @($manifest) 1 'manifest'
# Use fresh distributions. Each fixture contains only the files under test.
function New-Stage([string]$Name,[string]$Relative) {
    $dir="$work\Stages\$Name"
    $null=New-Item -ItemType Directory -Path (Join-Path $dir $Relative)
    return $dir
}
$page='End\Mods\FirstSetting'
$local='End\Binaries\Win64\reLink\Mods'
foreach ($layout in $page,"$local\FirstSetting","$local\FirstSetting\Release",'End\Binaries\Win64\plugins\Camera') {
    $stage=New-Stage ([Guid]::NewGuid().ToString('N')) $layout
    Copy-Item "$kit\examples\FirstSetting\*" "$stage\$layout"
    Expect-Result @('--package',"$stage\$layout")
    if ($layout -in $page,"$local\FirstSetting") {
        Expect-Result @('--staged',$stage) 0 'OK distribution'
    } else { Expect-Result @('--staged',$stage) 1 'will not be discovered' }
}
$stage=New-Stage 'Demo' $page
Copy-Item "$kit\examples\FirstSetting\*" "$stage\$page"
$demo="$work\Camera Demo.zip"
[IO.Compression.ZipFile]::CreateFromDirectory($stage,$demo)
$testZip="$kit\tools\Test-Distribution.ps1"
& $testZip $demo -Explain
if ($LASTEXITCODE) { throw 'ZIP of staged demo failed' }
$traversal="$work\Bad.zip"
$unsafe=[IO.Compression.ZipFile]::Open($traversal,[IO.Compression.ZipArchiveMode]::Create)
try { $null=$unsafe.CreateEntry('../escape.ini') } finally { $unsafe.Dispose() }
$blocked=$false
try { & $testZip $traversal } catch { $blocked=$_.Exception.Message.Contains('Unsafe ZIP name') }
if (!$blocked) { throw 'Invalid ZIP entry accepted' }
Write-Fixture "$stage\$page\helper.obj" 'inert'
Expect-Result @('--staged',$stage) 1 'development file'
$stage=New-Stage 'BadPak' $page
Copy-Item "$kit\examples\FirstSetting\*" "$stage\$page"
Write-Fixture "$stage\Unused.pak" 'inert'
Expect-Result @('--staged',$stage) 1 'Unrecognized PAK'
$stage=New-Stage 'Duplicate' $page
Copy-Item "$kit\examples\FirstSetting\*" "$stage\$page"
Copy-Item "$kit\examples\FirstSetting" "$stage\End\Mods\Copy" -Recurse
Expect-Result @('--staged',$stage) 1 'duplicate mod ID'
$stage=New-Stage 'Private' 'End\Binaries\Win64\reLink\Data'
Expect-Result @('--staged',$stage) 1 'player state'
$stage=New-Stage 'Loose' 'End\Content\Paks\~mods'
$pak="$stage\End\Content\Paks\~mods\First"
Write-Fixture "$pak.pak" 'inert'
Expect-Result @('--staged',$stage) 0 '1 automatic PAK'
Write-Fixture "$pak.reLink.json" '{"name":"First"}'
Expect-Result @('--staged',$stage) 0 'archive metadata'
Write-Fixture "$pak.utoc" 'inert'
Expect-Result @('--staged',$stage) 1 '.ucas'
$stage=New-Stage 'Owner' 'End\Mods\Client'
Copy-Item "$kit\examples\OptionalClient\reLink.json" "$stage\End\Mods\Client"
Write-Fixture "$stage\End\Mods\Client\plugin.asi" 'inert'
Expect-Result @('--staged',$stage)
$null=New-Item -ItemType Directory "$stage\End\Binaries\Win64\plugins"
Write-Fixture "$stage\End\Binaries\Win64\plugins\Renamed.asi" 'inert'
Expect-Result @('--staged',$stage) 1 'Duplicate native ownership'
Write-Fixture "$stage\End\Binaries\Win64\plugins\Renamed.asi" 'other'
Expect-Result @('--staged',$stage)
$stage=New-Stage 'Blueprint' 'End\Mods'
Copy-Item "$work\Blueprint" "$stage\End\Mods" -Recurse
Expect-Result @('--staged',$stage) 0 'RF_ApplySettings'
$stage=New-Stage 'Managed' $local
Copy-Item "$work\Archive" "$stage\$local" -Recurse
Expect-Result @('--staged',$stage)
function Get-FixtureBytes([string] $File) {
    return [Convert]::ToBase64String([IO.File]::ReadAllBytes($File))
}
function Invoke-GuideTrial([string] $File,[string] $Destination,[string[]] $Answers,
                           [int] $Code=0,[string] $Contains='Created') {
    $ErrorActionPreference='Continue'
    $original=(Get-FixtureBytes $File)
    $actual=($Answers | & $checker --guide $File $Destination trial.guide 'First Guide' 2>&1 | Out-String -Width 4096)
    if ($LASTEXITCODE -ne $Code -or !$actual.Contains($Contains)) {
        throw "Unexpected guide result $LASTEXITCODE for $File. Expected $Code $Contains. $actual"
    }
    if ((Get-FixtureBytes $File) -cne $original) { throw 'Source changed' }
    if ($Code -and (Test-Path -LiteralPath $Destination) -and $Contains -ne 'new or empty') {
        throw 'Failed guide created a folder'
    }
    return $actual
}
Expect-Result @('--help') 0 '--guide'
$ini="$kit\examples\QuickCamera\Camera.ini"
$json="$kit\examples\QuickHUD\HUD.json"
$camera="$work\Camera draft"
$hud="$work\HUD draft"
$log=Invoke-GuideTrial $ini $camera @('1,2,3','','','Show Guide','off','','number','','',
    '1 4 1','0 10 1','11','5','','dropdown','','','Standard|Wide','Standard','','write')
if ($log.Contains('unchanged') -or !$log.Contains('step grid') -or !$log.Contains('allowed step') -or
    @(Get-ChildItem -LiteralPath $camera -Force).Count -ne 1) { throw "Unexpected INI guide output $log" }
$draft=Get-Content -LiteralPath "$camera\reLink.json" -Raw -Encoding UTF8 | ConvertFrom-Json
if ($draft.settings.Count -ne 3 -or $draft.settings[0].default -ne $false -or
    $draft.settings[1].default -ne 5 -or $draft.settings[2].default -ne 'Standard') { throw 'INI defaults' }
$existing=(Get-FixtureBytes "$camera\reLink.json")
$null=Invoke-GuideTrial $ini $camera @('write') 1 'new or empty'
if ((Get-FixtureBytes "$camera\reLink.json") -cne $existing) { throw 'Overwrote existing manifest' }
Copy-Item -LiteralPath $ini -Destination $camera
Expect-Result @('--explain','--package',$camera) 0 'Guide | sample=On | default=Off'
$null=Invoke-GuideTrial $json $hud @('1,2,3','dropdown','','','Green|Blue','Blue','','','','','on','',
    'slider','','','1 10 1','3','','write')
$draft=Get-Content -LiteralPath "$hud\reLink.json" -Raw -Encoding UTF8 | ConvertFrom-Json
if ($draft.settings.Count -ne 3 -or $draft.settings[1].section -cne 'display' -or
    $draft.settings[1].default -isnot [bool] -or $draft.settings[2].default -is [string]) { throw 'JSON types' }
Copy-Item -LiteralPath $json -Destination $hud
Expect-Result @('--explain','--package',$hud) 0 'hints'
$null=Invoke-GuideTrial $ini "$work\Edited" @('1,4','','','','off','','','','','','',
    'remove 2','edit 1','toggle','enabled','Show Guide','on','live','write')
$draft=Get-Content -LiteralPath "$work\Edited\reLink.json" -Raw -Encoding UTF8 | ConvertFrom-Json
if ($draft.settings.Count -ne 1 -or $draft.settings[0].key -cne 'Guide' -or
    $draft.settings[0].apply -ne 'live' -or !$draft.settings[0].default) { throw 'Guide edits' }
Write-Fixture "$work\Mixed.json" '{"a":{"Mode":"1"},"b":{"Mode":"2"},"c":[3],"d":null}'
$log=Invoke-GuideTrial "$work\Mixed.json" "$work\Mixed" @('all','','','','','','','','','','','write')
$draft=Get-Content -LiteralPath "$work\Mixed\reLink.json" -Raw -Encoding UTF8 | ConvertFrom-Json
if (!$log.Contains('Skipped') -or $draft.settings.Count -ne 2 -or $draft.settings[0].default -isnot [string] -or
    $draft.settings[1].key -cne 'Mode' -or $draft.settings[0].id -eq $draft.settings[1].id) { throw 'Section IDs' }
$failed="$work\Cancelled"
$null=Invoke-GuideTrial $ini $failed @('1','','','','','','') 1 'Cancelled'
$null=Invoke-GuideTrial $json $failed @('all',':skip',':quit') 1 'Cancelled'
Write-Fixture "$work\Repeated.ini" "[Test]`nRate=4`nrate=3"
$null=Invoke-GuideTrial "$work\Repeated.ini" $failed @('x') 1 'Duplicate INI key'
Write-Fixture "$work\Bad.json" '{"a":1,"a":2}'
$null=Invoke-GuideTrial "$work\Bad.json" $failed @('x') 1 'Duplicate JSON key'
Write-Fixture "$work\Bad.json" '{"oops":'
$null=Invoke-GuideTrial "$work\Bad.json" $failed @('x') 1 'Invalid JSON'
Write-Fixture "$work\Bad.json" '{"a":[1],"b":{"c":{"d":2}},"e":null}'
$null=Invoke-GuideTrial "$work\Bad.json" $failed @('x') 1 'No supported settings'
$prior=New-Stage 'Upgrade' 'End\Binaries\Win64\reFramework\Mods\Example'
$folder="$prior\End\Binaries\Win64\reFramework\Mods\Example"
Copy-Item "$kit\examples\ManagedNative\reLink.json" "$folder\reFramework.json"
Write-Fixture "$folder\reFrameworkPlugin.dll" 'inert'
Expect-Result @('--package',$folder)
Expect-Result @('--staged',$prior)
Write-Fixture "$folder\reFramework.state.json" '{}'
Expect-Result @('--staged',$prior) 1 'player state'
if (Test-Path "$env:LOCALAPPDATA\reFramework") { throw 'Previous player settings accessed' }
if (Test-Path "$env:LOCALAPPDATA\reLink") { throw 'Player settings accessed' }
Write-Output 'Author kit, ten starters, guided manifests, binding diagnostics, staged layouts, and ZIP checks passed'
