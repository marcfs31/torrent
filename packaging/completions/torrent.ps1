# Completes the torrent command in PowerShell.

Register-ArgumentCompleter -Native -CommandName torrent, torrent.exe -ScriptBlock {
    param($word, $command, $cursor)

    $before = @($command.CommandElements |
        Select-Object -Skip 1 |
        Where-Object { $_.Extent.EndOffset -lt $cursor -or ($word -eq '' -and $_.Extent.EndOffset -le $cursor) } |
        ForEach-Object { if ($_ -is [System.Management.Automation.Language.StringConstantExpressionAst]) { $_.Value } else { $_.Extent.Text } })
    # The names of torrents are in UTF-8.
    $encoding = [Console]::OutputEncoding
    try {
        [Console]::OutputEncoding = [System.Text.UTF8Encoding]::new()
        $lines = @(& $command.CommandElements[0].Value __complete "=$word" @before 2> $null)
    } finally {
        [Console]::OutputEncoding = $encoding
    }
    foreach ($line in $lines) {
        # For files and folders there is nothing to return, because PowerShell then offers those.
        if ($line -and -not $line.StartsWith(':')) {
            $value, $meaning = $line -split "`t", 2
            if (-not $meaning) { $meaning = $value }
            [System.Management.Automation.CompletionResult]::new($value, $value, 'ParameterValue', $meaning)
        }
    }
}
