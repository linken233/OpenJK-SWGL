param([string]$Cfg, [string]$Name, [string]$Map = "mp/duel1", [int]$TimeoutSec = 240, [string[]]$Extra = @(), [string]$Bin = "bin")
$sp = 'C:\Users\lambe\AppData\Local\Temp\claude\d4d493264ce76e8b\e1e11374-bf7a-497c-88f3-2f5fac19b940\scratchpad'
$bin = "$sp\$Bin"; $homeDir = "$sp\home"
Copy-Item "$sp\cfg\$Cfg" "$homeDir\SWGL\$Cfg" -Force
$env:DISABLE_VULKAN_OBS_CAPTURE = "1"
$argsList = @("+set","fs_basepath",$bin,"+set","fs_homepath",$homeDir,"+set","r_fullscreen","0","+set","r_mode","-1",
  "+set","r_customwidth","1280","+set","r_customheight","720","+set","cl_renderer","rdsp-vulkan","+set","r_rtx","1",
  "+set","logfile","2") + $Extra + @("+devmap",$Map,"+exec",$Cfg)
$out = "$sp\logs\$Name.out.txt"; $err = "$sp\logs\$Name.err.txt"
New-Item -ItemType Directory -Force "$sp\logs" | Out-Null
$p = Start-Process -FilePath "$bin\SWGL_SP.x86_64.exe" -ArgumentList $argsList -WorkingDirectory $bin -RedirectStandardOutput $out -RedirectStandardError $err -PassThru
"PID $($p.Id)"
if (-not $p.WaitForExit($TimeoutSec * 1000)) { "TIMEOUT - still running PID $($p.Id)" } else { "EXIT $($p.ExitCode)" }


