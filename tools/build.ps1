$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
python .\tools\build_aap.py
exit $LASTEXITCODE
