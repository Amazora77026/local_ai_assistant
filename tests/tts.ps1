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
$old=$env:ASSISTANT_TTS_TEST
$env:ASSISTANT_TTS_TEST='1'
$p=Start-Process -FilePath '.\build\bin\Release\assistant_gui.exe'  -WindowStyle Normal -PassThru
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
 Send-Control 112
 Send-Control 112
 $start=Get-Date
 Send-Chat 'Привет'
 for($i=0;$i -lt 150;$i++) {
  Start-Sleep -Milliseconds 100
  $file=Get-Item build/tts-gui-test.wav -ErrorAction SilentlyContinue
  if($file -and $file.LastWriteTime -gt $start) {break}
 }
 Send-Control 113
 [GuiCheck]::read($chatBox)
 if(!$file -or $file.LastWriteTime -lt $start) {throw 'No WAV'}
 $file.Length
} finally { $env:ASSISTANT_TTS_TEST=$old; [void]$p.CloseMainWindow(); [void]$p.WaitForExit(8000) }