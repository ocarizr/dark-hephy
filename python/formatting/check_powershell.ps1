# Parse the input without executing it.
[Console]::InputEncoding = [System.Text.Encoding]::UTF8
$source = [Console]::In.ReadToEnd()
$tokens = $null
$errors = $null
$tree = [System.Management.Automation.Language.Parser]::ParseInput($source, [ref]$tokens, [ref]$errors)
if ($errors) {
    foreach ($problem in $errors) {
        [Console]::Error.WriteLine("line $($problem.Extent.StartLineNumber): $($problem.Message)")
    }

    exit 1
}

$lines = $source -split '\r?\n'
$controlTypes = [type[]]@(
    [System.Management.Automation.Language.IfStatementAst]
    [System.Management.Automation.Language.LoopStatementAst]
    [System.Management.Automation.Language.SwitchStatementAst]
    [System.Management.Automation.Language.TryStatementAst]
    [System.Management.Automation.Language.TrapStatementAst]
)
$functionType = [System.Management.Automation.Language.FunctionDefinitionAst]
$blocks = $tree.FindAll({
    param($node)
    $node -is [System.Management.Automation.Language.StatementBlockAst] -or
    $node -is [System.Management.Automation.Language.NamedBlockAst]
}, $true)
foreach ($block in $blocks) {
    for ($index = 0; $index -lt $block.Statements.Count - 1; $index++) {
        $statement = $block.Statements[$index]
        $next = $block.Statements[$index + 1]
        $body = if ($statement -is [System.Management.Automation.Language.AssignmentStatementAst]) {
            $statement.Right
        } else {
            $statement
        }

        if ($body -isnot $functionType -and $next -isnot $functionType -and
            -not ($controlTypes.Where({ $_.IsInstanceOfType($body) }, 'First'))) {
            continue
        }

        $end = $statement.Extent.EndLineNumber
        $start = $next.Extent.StartLineNumber
        $separated = $false
        for ($line = $end + 1; $line -lt $start; $line++) {
            if ([string]::IsNullOrWhiteSpace($lines[$line - 1])) {
                $separated = $true
                break
            }
        }

        if (-not $separated) {
            "$start expected a blank line after the block or around the function"
        }
    }
}

$branchKinds = [System.Management.Automation.Language.TokenKind[]]@(
    'ElseIf', 'Else', 'Catch', 'Finally'
)
$doEnds = [System.Collections.Generic.HashSet[int]]::new()
foreach ($loop in $tree.FindAll({
    param($node)
    $node -is [System.Management.Automation.Language.DoWhileStatementAst] -or
    $node -is [System.Management.Automation.Language.DoUntilStatementAst]
}, $true)) {
    [void]$doEnds.Add($loop.Body.Extent.EndOffset)
}

$previous = $null
foreach ($token in $tokens) {
    $kind = $token.Kind
    if ($kind -in @('NewLine', 'Comment', 'LineContinuation')) {
        continue
    }

    $line = $token.Extent.StartLineNumber
    $doTail = $kind -in @('While', 'Until') -and $previous -and
        $doEnds.Contains($previous.Extent.EndOffset)
    if (($kind -in $branchKinds -or $doTail) -and $line -gt 1 -and
        [string]::IsNullOrWhiteSpace($lines[$line - 2])) {
        "$line keep the continuation attached to its block"
    }

    $previous = $token
}
