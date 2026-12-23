$ErrorActionPreference='Stop'
$ts=Join-Path (Get-Location).Path 'turing-screen'
$zig=Join-Path $ts 'analysis\tools\zig\zig-x86_64-windows-0.17.1\zig.exe'
$env:ZIG_GLOBAL_CACHE_DIR=Join-Path $ts 'analysis\tools\zig\cache'
$env:ZIG_LOCAL_CACHE_DIR=Join-Path $ts 'analysis\tools\zig\cache-local'
$env:TMP=Join-Path $ts 'analysis\tools\zig\tmp'; $env:TEMP=$env:TMP
$src=Join-Path $ts 'openwrt\package\turing-screen\src'
$files=@('main.c','screen.c','png.c','config.c','util.c','metrics.c','render.c') | ForEach-Object { Join-Path $src $_ }
$targets=@('x86_64-linux-musl','aarch64-linux-musl','arm-linux-musleabihf','mipsel-linux-musleabi','mips-linux-musleabi','x86_64-windows-gnu')
$summary=@()
foreach($t in $targets){
  if($t -eq 'x86_64-windows-gnu'){ $dir=Join-Path $ts 'build\win-v411'; $name='turing-screen.exe' } else { $dir=Join-Path $ts ('build\cross-v411\'+$t); $name='turing-screen' }
  New-Item -ItemType Directory -Force -Path $dir | Out-Null
  $out=Join-Path $dir $name; $log=Join-Path $dir 'build.log'
  $sw=[System.Diagnostics.Stopwatch]::StartNew()
  & $zig cc '-target' $t '-O2' '-std=c11' '-D_GNU_SOURCE' '-Wall' '-Wextra' '-Wno-unused-function' '-Wno-unused-parameter' '-o' $out @files '-lm' 2>&1 | Set-Content -Path $log -Encoding utf8
  $code=$LASTEXITCODE; $sw.Stop()
  if($code -ne 0){ Get-Content $log -Tail 40; throw "build failed: $t" }
  $item=Get-Item $out; $sha=(Get-FileHash $out -Algorithm SHA256).Hash.ToLower()
  $warn=(Get-Content -Raw -ErrorAction SilentlyContinue $log); $wl=if($warn){($warn.Trim() -split "`n").Count}else{0}
  Write-Output ('{0} exit={1} bytes={2} sha256={3} elapsed={4:n1}s log_nonempty_lines={5}' -f $t,$code,$item.Length,$sha,$sw.Elapsed.TotalSeconds,$wl)
  $summary += [pscustomobject]@{target=$t;bytes=$item.Length;sha256=$sha;warnings_lines=$wl}
}
$summary | ConvertTo-Json | Set-Content -Path (Join-Path $ts 'build\v411-build-summary.json') -Encoding utf8
& (Join-Path $ts 'build\win-v411\turing-screen.exe') --version
