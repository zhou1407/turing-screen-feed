$ErrorActionPreference="Stop"
$ws=(Get-Location).Path; $ts=Join-Path $ws "turing-screen"; $out=Join-Path $ts "tests\output-v12-final"; New-Item -ItemType Directory -Force -Path $out | Out-Null
$exe=Join-Path $ts "build\win\turing-screen.exe"; $node="C:\Users\LYC-SERVER\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\node\bin\node.exe"; $feedScript=Join-Path $ts "tests\fixture_feed.mjs"
function Start-Feed([string]$coresName,[string]$rootName,[int]$duration){
  if($coresName){$env:FIXTURE_CORES=$coresName}; $root=Join-Path $ts ("tests\fixtures\"+$rootName)
  $p=Start-Process -FilePath $node -ArgumentList @($feedScript,$root,"$duration","100") -PassThru -WindowStyle Hidden -RedirectStandardError (Join-Path $out ("fixture-"+$rootName+".err.txt"))
  if($coresName){Remove-Item Env:FIXTURE_CORES -ErrorAction SilentlyContinue}; Start-Sleep -Milliseconds 1400; return @($p,$root)
}
function Run-Case([string]$name,[string]$root,[string[]]$extra){
 $json=Join-Path $out ($name+".json"); $err=Join-Path $out ($name+".err.txt"); $png=Join-Path $out ($name+".png"); $a=@("--root",$root,"--once","--json","--preview",$png,"--interval","1.0")+$extra
 $p=Start-Process -FilePath $exe -ArgumentList $a -PassThru -Wait -NoNewWindow -RedirectStandardOutput $json -RedirectStandardError $err
 Write-Output ("CASE {0} exit={1} json={2} png={3}" -f $name,$p.ExitCode,(Get-Item $json).Length,(Get-Item $png).Length)
 if($p.ExitCode -ne 0){Get-Content $err -Raw}
}
# Four-core rich views
$f=Start-Feed "" "live-root" 40000; $root=$f[1]
Run-Case "single" $root @("--iface","wan","--temp-source","hwmon2/temp1_input","--top","5")
Run-Case "four-temp" $root @("--iface","wan","--temp-source","hwmon0/temp1_input,hwmon0/temp2_input,hwmon1/temp1_input,hwmon2/temp1_input","--top","5")
Run-Case "single-top8" $root @("--iface","wan","--temp-source","hwmon2/temp1_input","--top","8")
Run-Case "multi-top8" $root @("--iface","wan","--temp-source","hwmon0/temp1_input,hwmon2/temp1_input,hwmon1/temp1_input","--top","8")
Run-Case "multi-nothreads" $root @("--iface","wan","--temp-source","hwmon0/temp1_input,hwmon2/temp1_input,hwmon1/temp1_input","--top","5","--show-threads","0")
Run-Case "multi-nomem" $root @("--iface","wan","--temp-source","hwmon0/temp1_input,hwmon2/temp1_input","--show-memory","0","--top","5")
Run-Case "single-top1" $root @("--iface","wan","--temp-source","hwmon2/temp1_input","--top","1")
Run-Case "uci-multilist" $root @("--config",(Join-Path $out "multi-list.config"))
Run-Case "uci-partial-invalid" $root @("--config",(Join-Path $out "partial-invalid.config"))
Run-Case "uci-all-invalid" $root @("--config",(Join-Path $out "all-invalid.config"))
Run-Case "uci-five-selected" $root @("--config",(Join-Path $out "five.config"))
Run-Case "legacy-temp-source" $root @("--iface","wan","--temp-source","hwmon2/temp1_input","--top","3")
if(-not $f[0].HasExited){Stop-Process -Id $f[0].Id -Force}
# Eight and sixteen cores
$f=Start-Feed "8" "live-root-8" 15000; Run-Case "cores8" $f[1] @("--iface","eth0","--top","5"); Run-Case "cores8_nothreads" $f[1] @("--iface","wan","--top","5","--show-threads","0"); if(-not $f[0].HasExited){Stop-Process -Id $f[0].Id -Force}
$f=Start-Feed "16" "live-root-16" 15000; Run-Case "cores16_top8" $f[1] @("--iface","eth0","--top","8","--show-memory","1","--show-threads","1","--temp-source","thermal_zone0,hwmon2/temp1_input,hwmon1/temp1_input"); if(-not $f[0].HasExited){Stop-Process -Id $f[0].Id -Force}
# Twenty and thirty-two cores, page rotation is tested separately
$f=Start-Feed "20" "live-root-20" 15000; Run-Case "cores20_p1" $f[1] @("--top","3","--cpu-first","16"); if(-not $f[0].HasExited){Stop-Process -Id $f[0].Id -Force}
$f=Start-Feed "32" "live-root-32" 20000; Run-Case "cores32_p0" $f[1] @("--iface","wan","--top","5"); Run-Case "cores32_p1" $f[1] @("--iface","wan","--top","5","--cpu-first","16"); Run-Case "cores32_top8_dense" $f[1] @("--iface","eth0","--top","8","--show-memory","1","--show-threads","1"); if(-not $f[0].HasExited){Stop-Process -Id $f[0].Id -Force}
Write-Output "REGRESSION_DONE"
