[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory, Position=0)][string]$Path,
    [ValidateSet('Preview','Local','Remote')][string]$Mode = 'Preview'
)

$ErrorActionPreference = 'Stop'
$irInput = (Resolve-Path -LiteralPath $Path).ProviderPath
$irCatalog = Join-Path $PSScriptRoot '../../../Build-Release/Release/Tools/SoluthmIRChartCatalog.exe'
if (!(Test-Path -LiteralPath $irCatalog -PathType Leaf)) {
    throw 'Build SoluthmIRChartCatalog in Build-Release with the Release configuration first.'
}

$irRows = @(& $irCatalog $irInput)
if ($LASTEXITCODE -ne 0) { throw 'Chart scan did not produce a registration list.' }
$irValues = @(foreach ($irRow in $irRows) {
    if ($irRow -cnotmatch '^([0-9a-f]{64})\t([1-9][0-9]{0,6})$' -or [int]$Matches[2] -gt 1000000) {
        throw 'Unexpected chart catalog output.'
    }
    "('$($Matches[1])',$($Matches[2]))"
})
if ($irValues.Count -eq 0) { throw 'No charts ready for registration.' }
Write-Host "$($irValues.Count) unique charts ready (mode: $Mode)."
if ($Mode -eq 'Preview') {
    Write-Output $irRows
    return
}

$irConfig = if ($Mode -eq 'Remote') { 'wrangler.production.toml' } else { 'wrangler.toml' }
$irTarget = Join-Path $PSScriptRoot $irConfig
if (!(Test-Path -LiteralPath $irTarget -PathType Leaf)) { throw "Missing $irTarget" }
if (!$PSCmdlet.ShouldProcess("$Mode D1 from $irTarget", "Register $($irValues.Count) charts")) { return }

$irState = Join-Path $PSScriptRoot '.wrangler'
New-Item -ItemType Directory -Force -Path $irState | Out-Null
$irSql = Join-Path $irState ('charts-' + [guid]::NewGuid().ToString('N') + '.sql')
try {
    $irStatements = for ($irIndex = 0; $irIndex -lt $irValues.Count; $irIndex += 100) {
        $irEnd = [Math]::Min($irValues.Count - 1, $irIndex + 99)
        'INSERT INTO ir_charts(chart_hash,notes) VALUES ' + ($irValues[$irIndex..$irEnd] -join ',') +
            ' ON CONFLICT(chart_hash) DO NOTHING;'
    }
    [IO.File]::WriteAllLines($irSql, [string[]]$irStatements)
    Push-Location -LiteralPath $PSScriptRoot
    try {
        $irLocation = if ($Mode -eq 'Remote') { '--remote' } else { '--local' }
        $irOptions = if ($Mode -eq 'Local') { @('--persist-to','.wrangler/ir-import') } else { @() }
        & npm.cmd exec --yes --package=wrangler@4.171.1 -- wrangler d1 execute DB $irLocation --config $irConfig --file $irSql @irOptions
        if ($LASTEXITCODE -ne 0) { throw 'Wrangler failed. You can retry without replacing existing charts.' }
    } finally { Pop-Location }
} finally { Remove-Item -LiteralPath $irSql -Force -ErrorAction SilentlyContinue }
