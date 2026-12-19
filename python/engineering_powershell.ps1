$ErrorActionPreference = 'Stop'
$tokens = $null
$errors = $null
$source = [Console]::In.ReadToEnd()
$root = [System.Management.Automation.Language.Parser]::ParseInput($source, [ref]$tokens, [ref]$errors)
if ($errors.Count) {
    throw "PowerShell syntax at line $($errors[0].Extent.StartLineNumber): $($errors[0].Message)"
}

$callables = { param($node) $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -or $node -is [System.Management.Automation.Language.ScriptBlockExpressionAst] }
$controlTypes = @('IfStatementAst', 'ForStatementAst', 'ForEachStatementAst', 'WhileStatementAst', 'DoWhileStatementAst', 'DoUntilStatementAst', 'SwitchStatementAst', 'TryStatementAst', 'TernaryExpressionAst')
$loopTypes = @('ForStatementAst', 'ForEachStatementAst', 'WhileStatementAst', 'DoWhileStatementAst', 'DoUntilStatementAst', 'TernaryExpressionAst')
$logicalOperators = @('And', 'Or', 'QuestionQuestion')
$result = [System.Collections.Generic.List[object]]::new()
foreach ($callable in $root.FindAll($callables, $true)) {
    $body = $callable.Body
    $name = $callable.Name
    if ($callable -is [System.Management.Automation.Language.ScriptBlockExpressionAst]) {
        $body = $callable.ScriptBlock
        $name = 'scriptblock'
    }

    $complexity = 1
    $nesting = 0
    foreach ($node in $body.FindAll({ param($item) $true }, $true)) {
        $depth = 0
        $ancestor = $node
        while ($ancestor -and $ancestor -ne $body -and -not (& $callables $ancestor)) {
            if ($ancestor.GetType().Name -in $controlTypes) {
                $depth++
            }

            $ancestor = $ancestor.Parent
        }

        if ($ancestor -ne $body) {
            continue
        }

        $nesting = [Math]::Max($nesting, $depth)
        $kind = $node.GetType().Name
        if ($kind -in @('IfStatementAst', 'SwitchStatementAst')) {
            $complexity += $node.Clauses.Count
        } elseif ($kind -in $loopTypes -or $kind -eq 'CatchClauseAst' -or
                  ($kind -eq 'BinaryExpressionAst' -and $node.Operator -in $logicalOperators)) {
            $complexity++
        }
    }

    $extent = $callable.Extent
    $bodyTokens = @($tokens | Where-Object {
        $_.Kind -notin @('Comment', 'NewLine', 'LineContinuation', 'EndOfInput') -and
        $_.Extent.StartOffset -ge $body.Extent.StartOffset -and $_.Extent.EndOffset -le $body.Extent.EndOffset
    } | ForEach-Object Text)
    $result.Add(@($name, $extent.StartLineNumber, ($extent.EndLineNumber - $extent.StartLineNumber + 1), $complexity, $nesting, $bodyTokens))
}

ConvertTo-Json -InputObject $result -Compress -Depth 8
