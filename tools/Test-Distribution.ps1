# Check only a local distribution. Never invoke a script or binary from the ZIP.
[CmdletBinding()]
param([Parameter(Mandatory,Position=0)] [string] $Path, [switch] $Explain)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$checker=Join-Path (Split-Path $PSScriptRoot -Parent) 'reFrameworkCheck.exe'
$inputItem=Get-Item -LiteralPath $Path
if ($inputItem.FullName -notmatch '^[a-z]:\\' -or ($inputItem.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'Use a local staging folder or ZIP without links.'
}
$flags=@('--staged')
if ($Explain) { $flags+='--explain' }
if ($inputItem.PSIsContainer) {
    & $checker @flags $inputItem.FullName
    exit $LASTEXITCODE
}
if ($inputItem.Extension -ne '.zip') { throw 'Choose a ZIP or its staged root containing End.' }

Add-Type -AssemblyName System.IO.Compression.FileSystem
$parent=[IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$leaf='reLink-Check-'+[Guid]::NewGuid().ToString('N')
$temp=(New-Item -ItemType Directory -Path (Join-Path $parent $leaf)).FullName
try {
    $zip=[IO.Compression.ZipFile]::OpenRead($inputItem.FullName)
    try {
        if ($zip.Entries.Count -gt 16384) { throw 'Too many ZIP entries.' }
        $buffer=New-Object byte[] 65536
        $remaining=1GB
        foreach ($entry in $zip.Entries) {
            $name=$entry.FullName.Replace('/','\')
            $parts=$name.TrimEnd('\').Split('\')
            if ($parts.Count -gt 32) { throw 'ZIP layout is too deep.' }
            foreach ($part in $parts) {
                if (!$part -or $part -match '[. ]$|^(con|prn|aux|nul|com[0-9\u00b9\u00b2\u00b3]|lpt[0-9\u00b9\u00b2\u00b3]) *(?:\.|$)' -or
                    $part.IndexOfAny([IO.Path]::GetInvalidFileNameChars()) -ge 0) { throw "Unsafe ZIP name $name" }
            }
            $file=[IO.Path]::GetFullPath([IO.Path]::Combine($temp,$name))
            if (!$file.StartsWith($temp+'\',[StringComparison]::OrdinalIgnoreCase)) { throw "Unsafe ZIP name $name" }
            if ($name.EndsWith('\')) { continue }
            if ($entry.Length -gt $remaining) { throw 'ZIP expands beyond 1 GiB. Check the staged directory instead.' }
            $null=[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($file))
            $source=$entry.Open()
            try {
                # Materialize only ordinary files. Refuse duplicate names and bound actual decoded bytes.
                $output=[IO.File]::Open($file,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
                try {
                    while (($n=$source.Read($buffer,0,$buffer.Length)) -gt 0) {
                        $remaining-=$n
                        if ($remaining -lt 0) { throw 'Too much expanded data. Check the staged directory instead.' }
                        $output.Write($buffer,0,$n)
                    }
                    if ($output.Length -ne $entry.Length) { throw "Incomplete ZIP entry $name" }
                } finally { $output.Dispose() }
            } finally { $source.Dispose() }
        }
    } finally { $zip.Dispose() }
    & $checker @flags $temp
    $result=$LASTEXITCODE
} finally {
    $actual=(Resolve-Path -LiteralPath $temp).Path
    if ($actual -ne (Join-Path $parent $leaf) -or ((Get-Item -LiteralPath $actual).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Unexpected ZIP check folder.'
    }
    Remove-Item -LiteralPath $actual -Recurse -Force
}
exit $result
