$ErrorActionPreference='Stop'
$node='C:\Users\LYC-SERVER\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\node\bin\node.exe'
$root='C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\fixtures\v41-net-root'
$env:FIXTURE_NET_BRIDGE='1'
$feed=Start-Process -FilePath $node -ArgumentList @('C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\fixture_feed.mjs',$root,'30000','20') -PassThru -WindowStyle Hidden -RedirectStandardError 'C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41\fixture-rotation.err.txt'
Remove-Item Env:FIXTURE_NET_BRIDGE
Start-Sleep -Milliseconds 1500
$exe='C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\build\v41\turing-screen.exe'
$six='hwmon0/temp1_input,hwmon0/temp2_input,hwmon1/temp1_input,hwmon2/temp1_input,thermal_zone0,thermal_zone1'
foreach($rot in @('0','90','180','270')){ $n='rot-'+$rot; $args=@('--iface','br-lan','--wan-iface','auto','--temp-source',$six,'--rotation',$rot,'--once','--json','--preview',('C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41\'+$n+'.png'),'--interval','0.4','--root',$root); $p=Start-Process -FilePath $exe -ArgumentList $args -PassThru -Wait -NoNewWindow -RedirectStandardOutput ('C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41\'+$n+'.json') -RedirectStandardError ('C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41\'+$n+'.err.txt'); $j=Get-Content -Raw ('C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41\'+$n+'.json') | ConvertFrom-Json; Write-Output ('{0} exit={1} rotation={2} view={3}x{4} lan_rx={5} lan_tx={6} wan_rx={7} wan_tx={8} temps={9}' -f $n,$p.ExitCode,$j.rotation,$j.view_width,$j.view_height,$j.net.rx_bps,$j.net.tx_bps,$j.wan.rx_bps,$j.wan.tx_bps,$j.temps.Count) }
if($feed -and -not $feed.HasExited){Stop-Process -Id $feed.Id -Force -ErrorAction SilentlyContinue}
