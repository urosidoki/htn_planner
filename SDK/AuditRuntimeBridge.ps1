# Copyright (c) 2026 Jose Antonio Escribano joseantonioescribanoayllon@gmail.com
param([string]$OutputPath = "$PSScriptRoot/../build/logs/runtime-bridge-audit.md")
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
if (!(Get-Command python -ErrorAction SilentlyContinue)) { throw 'Python 3 is required for SDK runtime bridge validation' }
& python "$PSScriptRoot/AuditRuntimeBridge.py" --root $root --report $OutputPath
if ($LASTEXITCODE) { throw 'Runtime bridge source audit failed' }
& python -m unittest discover -s "$PSScriptRoot/tests" -p test_runtime_bridge_audit.py
if ($LASTEXITCODE) { throw 'Runtime bridge audit regression tests failed' }
