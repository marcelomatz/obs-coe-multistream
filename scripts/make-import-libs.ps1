$ErrorActionPreference = "Stop"

function Make-ImportLib {
  param(
    [string]$DllPath,
    [string]$LibOut
  )
  $dllName = [System.IO.Path]::GetFileName($DllPath)
  $defOut = [System.IO.Path]::ChangeExtension($LibOut, ".def")
  $lines = New-Object System.Collections.Generic.List[string]
  $lines.Add("LIBRARY `"$dllName`"")
  $lines.Add("EXPORTS")

  $dump = & dumpbin /EXPORTS $DllPath
  if ($LASTEXITCODE -ne 0) {
    throw "dumpbin failed for $DllPath"
  }

  $seen = New-Object System.Collections.Generic.HashSet[string]
  foreach ($line in $dump) {
    if ($line -match '^\s*\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+([A-Za-z0-9_@?$]+)') {
      $sym = $Matches[1]
      if ($seen.Add($sym)) {
        $lines.Add("  $sym")
      }
    }
  }

  [System.IO.File]::WriteAllLines($defOut, $lines, [System.Text.Encoding]::ASCII)
  Write-Host "Generated $defOut with $($seen.Count) exports."

  & lib /NOLOGO /MACHINE:X64 "/DEF:$defOut" "/OUT:$LibOut"
  if ($LASTEXITCODE -ne 0) {
    throw "lib.exe failed for $dllName"
  }
}

Make-ImportLib -DllPath "obs-sdk\runtime\bin\64bit\obs.dll" -LibOut "obs-sdk\lib\obs.lib"
Make-ImportLib -DllPath "obs-sdk\runtime\bin\64bit\obs-frontend-api.dll" -LibOut "obs-sdk\lib\obs-frontend-api.lib"
