$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force -Path 'C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41' | Out-Null
$node='C:\Users\LYC-SERVER\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\node\bin\node.exe'
$root='C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\fixtures\v41-net-root'
$env:FIXTURE_NET_BRIDGE='1'
$feed=Start-Process -FilePath $node -ArgumentList @('C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\fixture_feed.mjs',$root,'45000','20') -PassThru -WindowStyle Hidden -RedirectStandardError 'C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41\fixture.err.txt'
Remove-Item Env:FIXTURE_NET_BRIDGE
Start-Sleep -Milliseconds 1500
Write-Output ('feed pid='+$feed.Id+' alive='+(-not $feed.HasExited))
$global:feed=$feed
$exe='C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\build\v41\turing-screen.exe'
function Case([string]$name,[string[]]$extra){ $a=@('--once','--json','--preview',('C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41\'+$name+'.png'),'--interval','0.4','--root',$root)+$extra; $p=Start-Process -FilePath $exe -ArgumentList $a -PassThru -Wait -NoNewWindow -RedirectStandardOutput ('C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41\'+$name+'.json') -RedirectStandardError ('C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41\'+$name+'.err.txt'); Write-Output ('CASE {0} exit={1} json={2} png={3}' -f $name,$p.ExitCode,(Get-Item ('C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41\'+$name+'.json')).Length,(Get-Item ('C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41\'+$name+'.png')).Length); Write-Output (Get-Content ('C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\tests\output-v41\'+$name+'.err.txt') -Raw) }
Case 'default-config' @('--config','C:\Users\LYC-SERVER\Documents\deepseek-harness\default-workspace\turing-screen\openwrt\package\turing-screen\files\turing-screen.config','--temp-source','hwmon0/temp1_input,hwmon0/temp2_input,hwmon1/temp1_input,hwmon2/temp1_input,thermal_zone0,thermal_zone1')
Case 'single-eth0-wan-wan' @('--iface','eth0','--wan-iface','wan','--temp-source','hwmon0/temp1_input')
Case 'lan-only-novan' @('--iface','br-lan','--show-wan','0','--temp-source','hwmon0/temp1_input,hwmon1/temp1_input,thermal_zone0')
Case 'missing-wan-explicit' @('--iface','br-lan','--wan-iface','not-a-real-iface','--temp-source','hwmon0/temp1_input')
if($global:feed -and -not $global:feed.HasExited){Stop-Process -Id $global:feed.Id -Force -ErrorAction SilentlyContinue}; Write-Output stopped-feed
