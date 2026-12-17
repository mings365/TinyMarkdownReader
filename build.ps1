param([string]$Zig = $env:ZIG_EXE, [string]$OutputPath, [switch]$IncludeTests)
$ErrorActionPreference = 'Stop'
$projectRoot = $PSScriptRoot
if (-not $Zig) {
    $found = Get-Command zig -ErrorAction SilentlyContinue
    if ($found) { $Zig = $found.Source }
}
if (-not $Zig) {
    $localTools = Join-Path $env:LOCALAPPDATA 'CodexTools\zig'
    if (Test-Path -LiteralPath $localTools) {
        $found = Get-ChildItem -LiteralPath $localTools -Directory | Sort-Object Name -Descending |
            ForEach-Object { Join-Path $_.FullName 'zig.exe'; Join-Path $_.FullName 'ziglang\zig.exe' } | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
        if ($found) { $Zig = $found }
    }
}
if (-not $Zig -or -not (Test-Path -LiteralPath $Zig)) { throw 'Set ZIG_EXE or install Zig as a build tool (not a runtime requirement).' }
$zigRoot = Split-Path -Parent $Zig
$variant = if ($IncludeTests) {'tests'} else {'release'}
$buildRoot = Join-Path $projectRoot ('build\' + $variant)
$sourceRoot = Join-Path $projectRoot 'src'
New-Item -ItemType Directory -Path $buildRoot -Force | Out-Null
$objects = @()
$sources = Get-ChildItem -LiteralPath (Join-Path $projectRoot 'src') -Filter '*.cpp' -Recurse | Sort-Object FullName
foreach ($source in $sources) {
    if(-not $IncludeTests -and $source.Name -in @('self_test.cpp','benchmark.cpp')){continue}
    $relative = $source.FullName.Substring($sourceRoot.Length + 1)
    $objectPath = Join-Path $buildRoot ($relative + '.obj')
    New-Item -ItemType Directory -Path (Split-Path -Parent $objectPath) -Force | Out-Null
    $arguments = @('c++','-c','-target','x86_64-windows-gnu','-std=c++17','-Oz','-flto','-ffunction-sections','-fdata-sections','-Wall','-Wextra',
        '-Wno-missing-field-initializers','-Wno-unused-private-field','-nostdlib','-nostdlib++',
        '-fno-exceptions','-fno-rtti','-fno-threadsafe-statics','-DUNICODE','-D_UNICODE','-D_WIN32_WINNT=0x0A00',
        '-isystem',(Join-Path $zigRoot 'lib\libc\include\any-windows-any'),
        '-isystem',(Join-Path $zigRoot 'lib\include'),$source.FullName,'-o',$objectPath)
    if($IncludeTests){$arguments+='-DMDREADER_TESTS'}
    if($source.Name -eq 'main.cpp'){$arguments+='-fms-extensions'} # COFF linker directives for read-only section merging.
    & $Zig @arguments
    if ($LASTEXITCODE -ne 0) { throw ('Compilation failed: ' + $source.Name) }
    $objects += $objectPath
}
$candidate = Join-Path $buildRoot 'TinyMarkdownReader.exe'
$resourcePath=Join-Path $buildRoot 'app.res'
& $Zig rc /i (Join-Path $projectRoot 'src\app') /fo $resourcePath (Join-Path $projectRoot 'src\app\app.rc')
if($LASTEXITCODE -ne 0){throw 'Resource compilation failed.'}
$objects+=$resourcePath
$systemImports=@()
foreach($definition in Get-ChildItem -LiteralPath (Join-Path $projectRoot 'src') -Filter '*.def' -Recurse){
    $importPath=Join-Path $buildRoot ($definition.BaseName+'.lib')
    & $Zig dlltool -m i386:x86-64 -d $definition.FullName -l $importPath
    if($LASTEXITCODE -ne 0){throw ('Could not generate system import descriptors: '+$definition.Name)}
    $systemImports+=$importPath
}
$arguments = @('build-exe') + $objects + $systemImports + @('-target','x86_64-windows-gnu','-O','ReleaseSmall',
    '-flto','-fentry=app_start','--subsystem','windows','-fno-compiler-rt','-fstrip',('-femit-bin=' + $candidate),
    '-ladvapi32','-lkernel32','-luser32','-lgdi32','-lcomctl32','-lcomdlg32','-lshell32','-lole32',
    '-ld2d1','-ldwrite','-ld3d11','-lprntvpt','-lwinspool','-lshlwapi',
    '--verbose-link')
# Keep exact link inputs: import audit alone cannot detect an embedded runtime.
$ErrorActionPreference = 'Continue' # Windows PowerShell reports native stderr as ErrorRecord, even for successful verbose linking.
try { $linkLog = & $Zig @arguments 2>&1; $linkExit = $LASTEXITCODE }
finally { $ErrorActionPreference = 'Stop' }
$linkLog | Out-File -LiteralPath (Join-Path $buildRoot 'link.txt') -Encoding utf8
if ($linkExit -ne 0) { $linkLog | Write-Output; throw 'Native linking failed.' }
if (($linkLog -join "`n") -match '(?i)(compiler_rt|libc\+\+|vcruntime|libstdc\+\+|libgcc|[\\/]libc\.lib)') { throw 'Unexpected static runtime in link inputs.' }
& (Join-Path $projectRoot 'tests\audit-pe.ps1') -Path $candidate
if (-not $OutputPath) {
    $OutputPath = if ($IncludeTests) {Join-Path $buildRoot 'TinyMarkdownReader.tests.exe'} else {Join-Path $projectRoot 'TinyMarkdownReader.exe'}
}
Copy-Item -LiteralPath $candidate -Destination $OutputPath -Force
Write-Output ('Built ' + $OutputPath + ': ' + (Get-Item -LiteralPath $candidate).Length + ' bytes (x64, system DLLs only).')
