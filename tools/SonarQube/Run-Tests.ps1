# Run-Tests.ps1
Param(
    [String]$Platform = "x64",
    [String]$Configuration = "Debug",
    [String]$HomePath = [System.IO.Path]::GetFullPath("$PSScriptRoot\..\..")
)

$startProcessParams = @{
  FilePath = "python.exe"
  ArgumentList = @(
    "src/main/py/run_ctest.py",
    "--test-dir", "build/$Platform/CMakeTools",
    "--config", $Configuration
  )
  NoNewWindow = $true
  WorkingDirectory = $HomePath
  PassThru = $true
  Wait = $true
}
$p = Start-Process @startProcessParams

if ($p.ExitCode -ne 0) {
  throw "run_ctest was Failed."
}
