param([Parameter(Mandatory)][string]$WavFile)
Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class GuiCheck {
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h,int m,int w,string l);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h,int m,int w,StringBuilder l);
 public static string read(IntPtr h){var s=new StringBuilder(50000);SendMessage(h,13,s.Capacity,s);return s.ToString();}
}
"@
$p=Start-Process -FilePath '.\build\bin\Release\assistant_gui.exe' -ArgumentList '--dry-run' -WindowStyle Normal -PassThru
function Wait-ReadyWindow {
 for ($k=0;$k -lt 1300;$k++) {
  Start-Sleep -Milliseconds 100
  $p.Refresh()
  if ($p.HasExited) {throw "Exit $($p.ExitCode)"}
  $h=$p.MainWindowHandle
  if ($h -and [GuiCheck]::IsWindowEnabled([GuiCheck]::GetDlgItem($h,103))) {return}
 }
 throw 'Window timeout'
}
function Send-Control([int]$id) { [void][GuiCheck]::SendMessage($p.MainWindowHandle,273,$id,''); Wait-ReadyWindow }
function Send-Chat([string]$text) { [void][GuiCheck]::SendMessage($inputBox,12,0,$text); Send-Control 103 }
try {
 Wait-ReadyWindow
 $chatBox=[GuiCheck]::GetDlgItem($p.MainWindowHandle,101)
 $inputBox=[GuiCheck]::GetDlgItem($p.MainWindowHandle,102)
 Send-Control 106
 if ([GuiCheck]::read($chatBox) -notmatch 'Найдено:') {throw 'Apps failed'}
 Send-Control 107
 [void][GuiCheck]::SendMessage($inputBox,12,0,'открой калькулятор')
 Send-Control 111
 if ([GuiCheck]::read($chatBox) -notmatch 'open_app') {throw 'Route failed'}
 Send-Control 105
 if ([GuiCheck]::read($chatBox) -notmatch 'get_ram') {throw ('Tools: '+[GuiCheck]::read($chatBox))}
 Send-Control 108
 if ([GuiCheck]::read($chatBox) -match 'get_ram') {throw 'Reset failed'}
 Send-Chat 'Привет'
 Send-Chat 'Открой блокнот'
 foreach ($attempt in 1..3) {
 $sw=[Diagnostics.Stopwatch]::StartNew()
 Send-Chat "/voice $WavFile"
 $sw.Stop()
 $sw.Elapsed.TotalSeconds
 }
 if (([regex]::Matches([GuiCheck]::read($chatBox), "get_ram")).Count -ne 3) {throw "Expected three voice commands"}
 Send-Control 109
 Send-Chat "/voice $WavFile"
 if ([GuiCheck]::read($inputBox) -notmatch 'оперативной памяти') {throw 'Preview failed'}
 "PASS GUI and voice preview"

} finally {
 if (!$p.HasExited) { [void]$p.CloseMainWindow(); [void]$p.WaitForExit(8000) }
}