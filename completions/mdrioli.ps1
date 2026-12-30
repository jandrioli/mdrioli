# PowerShell completion for mdrioli (made by: mdrioli completion powershell)
Register-ArgumentCompleter -Native -CommandName mdrioli -ScriptBlock {
  param($wordToComplete, $commandAst, $cursorPosition)
  $flags = @('-a', '--all', '--config', '-h', '--help', '-l', '--line-numbers', '-p', '--pager', '-n', '--preserve-new-lines', '-s', '--style', '-t', '--tui', '-v', '--version', '-w', '--width', '--gradient', '--live', '--no-haze', '--no-links', '--allow-large-input')
  $styles = @('ascii', 'auto', 'dark', 'dracula', 'light', 'notty', 'pink', 'tokyo-night')
  $commands = @('completion', 'config', 'help')
  $shells = @('bash', 'fish', 'powershell', 'zsh')
  $words = @($commandAst.CommandElements | ForEach-Object { $_.ToString() })
  $previous = if ($wordToComplete -eq '') { $words[-1] } elseif ($words.Count -ge 2) { $words[-2] } else { '' }
  $candidates = switch -Regex ($previous) {
    '^(-s|--style)$' { $styles }
    '^completion$' { $shells }
    '^help$' { $commands }
    '^(-w|--width|--config)$' { @() }
    default { if ($wordToComplete -like '-*') { $flags } else { $commands } }
  }
  $candidates | Where-Object { $_ -like "$wordToComplete*" } | ForEach-Object {
    [System.Management.Automation.CompletionResult]::new($_, $_, 'ParameterValue', $_)
  }
}
