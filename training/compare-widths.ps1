param(
    [Parameter(Mandatory)][string]$Data,
    [string]$Python = 'python',
    [int]$Seed = 67901,
    [int]$Epochs = 80,
    [string]$Output = "build/widths-$Seed"
)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force -Path $Output | Out-Null
$script = Join-Path $PSScriptRoot 'train-value.py'
foreach ($width in 256,32,128) {
    foreach ($mode in 'plain','sym') {
        $prefix = Join-Path $Output "$width-$mode"
        $options = @('--soft-labels', '--filter-orbits', '--hidden', $width, ($width / 2),
                     '--seed', $Seed, '--data-seed', 67902, '--learning-rate', '0.0005',
                     '--epochs', $Epochs)
        if ($mode -eq 'sym') { $options += '--symmetry' }
        Write-Output "Training $prefix"
        & $Python -B -u $script "$Data/depth5.train.jsonl" "$Data/depth5.validation.jsonl" $prefix @options > "$prefix.log"
        if ($LASTEXITCODE -ne 0) { throw "Training failed for $prefix" }
        Get-Content "$prefix.log" -Tail 1
    }
}
