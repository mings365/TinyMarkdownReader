param([Parameter(Mandatory)][string]$Path)
$ErrorActionPreference = 'Stop'
$pe = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Path).Path)
function U16([int]$Offset) { [BitConverter]::ToUInt16($pe,$Offset) }
function U32([int]$Offset) { [BitConverter]::ToUInt32($pe,$Offset) }
if ((U16 0) -ne 0x5a4d) { throw 'Missing DOS header.' }
$header = [int](U32 0x3c)
if ((U32 $header) -ne 0x4550) { throw 'Missing PE header.' }
if ((U16 ($header+4)) -ne 0x8664) { throw 'Expected x64.' }
$optional = $header + 24
if ((U16 $optional) -ne 0x20b) { throw 'Expected PE32+.' }
if (((U16 ($optional+70)) -band 0x140) -ne 0x140) { throw 'DEP/ASLR flags missing.' }
if ((U16 ($optional+68)) -ne 2) { throw 'Expected Windows GUI subsystem.' }
$sections = @()
for ($i=0; $i -lt (U16 ($header+6)); $i++) {
    $s = $optional + (U16 ($header+20)) + $i*40
    $name = [Text.Encoding]::ASCII.GetString($pe,$s,8).Trim([char]0)
    if ($name -eq '.CRT') { throw 'Unexpected CRT initializer section.' }
    $flags=U32 ($s+36)
    if(($flags -band 0x20000000) -and ($flags -band 2147483648)){throw 'Writable executable section is forbidden.'}
    $sections += @{Rva=(U32 ($s+12)); Size=[Math]::Max((U32 ($s+8)),(U32 ($s+16))); Raw=(U32 ($s+20)); Flags=$flags}
}
function RvaOffset([uint32]$Rva) {
    foreach ($s in $sections) { if ($Rva -ge $s.Rva -and $Rva -lt ($s.Rva+$s.Size)) { return [int]($s.Raw+$Rva-$s.Rva) } }
    throw ('Invalid RVA: ' + $Rva)
}
$directory = $optional + 112
$unwindRva=U32 ($directory+3*8);$unwindSize=U32 ($directory+3*8+4)
if(-not $unwindRva -or -not $unwindSize -or $unwindSize%12){throw 'Missing or invalid x64 exception directory.'}
$unwind=RvaOffset $unwindRva
$null=RvaOffset ($unwindRva+$unwindSize-1)
$previousStart=0
for($entry=$unwind;$entry -lt $unwind+$unwindSize;$entry+=12){
    $begin=U32 $entry;$end=U32 ($entry+4);$info=U32 ($entry+8)
    if($begin -lt $previousStart -or $end -le $begin){throw 'Invalid runtime function range.'}
    $code=@($sections | Where-Object {$begin -ge $_.Rva -and $end -le $_.Rva+$_.Size -and ($_.Flags -band 0x20000000)})
    if($code.Count -ne 1){throw 'Runtime function is outside executable code.'}
    $null=RvaOffset $info
    $previousStart=$begin
}
if ((U32 ($directory+14*8)) -ne 0) { throw '.NET CLR header is forbidden.' }
if ((U32 ($directory+13*8)) -ne 0) { throw 'Delay imports must be explicitly audited before use.' }
$imports = @()
$table = RvaOffset (U32 ($directory+8))
for ($i=$table; (U32 ($i+12)) -ne 0; $i+=20) {
    $offset = RvaOffset (U32 ($i+12)); $end=$offset
    while ($end -lt $pe.Length -and $pe[$end] -ne 0) { $end++ }
    $dll = [Text.Encoding]::ASCII.GetString($pe,$offset,$end-$offset)
    if ($dll -notmatch '^(?i:(?:kernel32|user32|gdi32|comctl32|comdlg32|shell32|ole32|advapi32|d2d1|d3d11|prntvpt|shlwapi|dwrite|windowscodecs|ucrtbase|api-ms-win-crt-string-l1-1-0)\.dll|winspool\.drv)$') { throw ('Non-allowlisted import: ' + $dll) }
    $imports += $dll
}
Write-Output ('PE audit passed: ' + ($imports -join ', '))
