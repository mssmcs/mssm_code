# There's no param block here, because PowerShell's own $args keeps track of which arguments are
# names, such as -Template. An array of strings would lose that.

$scriptPath = Join-Path $PSScriptRoot "../tools/new_app.ps1"
if (-not (Test-Path -LiteralPath $scriptPath)) {
    throw "Cannot find tools/new_app.ps1 at: $scriptPath"
}

& $scriptPath @args
exit $LASTEXITCODE
