param(
    [string]$TargetDir = 'src',
    [string]$OutputFile = 'codetree.txt'
)

$ErrorActionPreference = 'Stop'

$root = (Resolve-Path -LiteralPath $TargetDir).Path.TrimEnd('\', '/')
$rootName = Split-Path $root -Leaf
$outPath = [System.IO.Path]::GetFullPath([System.IO.Path]::Combine((Get-Location).ProviderPath, $OutputFile))
$outLeaf = [regex]::Escape((Split-Path $outPath -Leaf))

$skipDirPatterns = @(
    '^\.git$', '^\.vs$', '^\.vscode$', '^\.pio$',
    '^build(-.*)?$', '^cmake-build-.*$', '^CMakeFiles$',
    '^bin$', '^obj$', '^out$', '^x64$', '^x86$',
    '^Debug$', '^Release$', '^RelWithDebInfo$', '^MinSizeRel$',
    '^node_modules$', '^__pycache__$', '^dist$'
)

$skipFilePatterns = @(
    "^$outLeaf$", '^codetree\.txt$', '^CMakeCache\.txt$', '^build\.ninja$',
    '^compile_commands\.json$', '\.log$', '\.tlog$', '\.lastbuildstate$',
    '\.map$', '\.ilk$', '\.pdb$', '\.obj$', '\.o$', '\.lib$', '\.a$',
    '\.dll$', '\.exe$', '\.so$', '\.dylib$', '\.user$',
    '^(moc_|ui_|qrc_).*\.(cpp|h)$'
)

$folderIcon = [char]::ConvertFromUtf32(0x1F4C1) # folder
$fileIcon   = [char]::ConvertFromUtf32(0x1F4C4) # file
$branch     = "$([char]0x251C)$([char]0x2500)$([char]0x2500) "
$lastBranch = "$([char]0x2514)$([char]0x2500)$([char]0x2500) "
$pipe       = "$([char]0x2502)   "
$blank      = "    "

function Test-Skip([string]$name, [string[]]$patterns) {
    foreach ($p in $patterns) {
        if ($name -imatch $p) { return $true }
    }
    return $false
}

function Test-Binary([string]$path) {
    $fs = [System.IO.File]::OpenRead($path)
    try {
        $buf = New-Object byte[] 8192
        $read = $fs.Read($buf, 0, $buf.Length)
        if ($read -eq 0) { return $false }
        if ($read -ge 2 -and (
            ($buf[0] -eq 0xFF -and $buf[1] -eq 0xFE) -or
            ($buf[0] -eq 0xFE -and $buf[1] -eq 0xFF))) {
            return $false
        }
        return ([Array]::IndexOf($buf, [byte]0, 0, $read) -ge 0)
    } finally {
        $fs.Dispose()
    }
}

function Read-TextFile([string]$path) {
    $bytes = [System.IO.File]::ReadAllBytes($path)
    if ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF) {
        return [System.Text.Encoding]::UTF8.GetString($bytes, 3, $bytes.Length - 3)
    }
    if ($bytes.Length -ge 2 -and $bytes[0] -eq 0xFF -and $bytes[1] -eq 0xFE) {
        return [System.Text.Encoding]::Unicode.GetString($bytes, 2, $bytes.Length - 2)
    }
    if ($bytes.Length -ge 2 -and $bytes[0] -eq 0xFE -and $bytes[1] -eq 0xFF) {
        return [System.Text.Encoding]::BigEndianUnicode.GetString($bytes, 2, $bytes.Length - 2)
    }
    return [System.Text.Encoding]::UTF8.GetString($bytes)
}

$sb = [System.Text.StringBuilder]::new()
$files = [System.Collections.Generic.List[System.IO.FileInfo]]::new()

function Write-Tree([string]$dir, [string]$prefix) {
    $items = @(Get-ChildItem -LiteralPath $dir -Force |
        Where-Object {
            if ($_.PSIsContainer) {
                -not (Test-Skip $_.Name $skipDirPatterns)
            } else {
                (-not (Test-Skip $_.Name $skipFilePatterns)) -and (-not (Test-Binary $_.FullName))
            }
        } |
        Sort-Object Name)

    for ($i = 0; $i -lt $items.Count; $i++) {
        $item = $items[$i]
        $isLast = ($i -eq $items.Count - 1)
        $conn = if ($isLast) { $lastBranch } else { $branch }
        $nextPrefix = $prefix + $(if ($isLast) { $blank } else { $pipe })

        if ($item.PSIsContainer) {
            [void]$sb.AppendLine("$prefix$conn$folderIcon $($item.Name)")
            Write-Tree $item.FullName $nextPrefix
        } else {
            $rel = $item.FullName.Substring($root.Length).TrimStart('\', '/')
            [void]$sb.AppendLine("$prefix$conn$fileIcon $rel")
            $files.Add($item)
        }
    }
}

[void]$sb.AppendLine("$folderIcon $rootName")
Write-Tree $root ''
[void]$sb.AppendLine()

foreach ($f in $files) {
    $rel = $f.FullName.Substring($root.Length).TrimStart('\', '/')
    $lang = $f.Extension.TrimStart('.').ToLowerInvariant()
    $text = Read-TextFile $f.FullName

    $maxTicks = 0
    foreach ($m in [regex]::Matches($text, '`+')) {
        if ($m.Length -gt $maxTicks) { $maxTicks = $m.Length }
    }
    $fence = '`' * [Math]::Max(3, $maxTicks + 1)

    [void]$sb.AppendLine("// File: $rootName\$rel")
    [void]$sb.AppendLine()
    [void]$sb.AppendLine("$fence$lang")
    [void]$sb.AppendLine($text)
    [void]$sb.AppendLine($fence)
    [void]$sb.AppendLine()
}

[System.IO.File]::WriteAllText($outPath, $sb.ToString(), [System.Text.UTF8Encoding]::new($false))
Write-Host "Wrote $($files.Count) files to $outPath"