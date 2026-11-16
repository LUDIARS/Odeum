# Prepare local operator-token storage. This does not start the lesson service.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$repo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if (-not (Test-Path -LiteralPath (Join-Path $repo '.git') -PathType Container)) {
    throw 'Run the merged script from the canonical repository, not a worktree.'
}
$directory = Join-Path $repo '.lesson-private'
if (Test-Path -LiteralPath $directory) {
    $entry = Get-Item -LiteralPath $directory -Force
    if (-not $entry.PSIsContainer -or ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Private storage must be a real directory, not a file or reparse point.'
    }
}
$owner = [Security.Principal.WindowsIdentity]::GetCurrent().User
$system = [Security.Principal.SecurityIdentifier]::new('S-1-5-18')
$acl = [Security.AccessControl.DirectorySecurity]::new()
$acl.SetOwner($owner)
$acl.SetAccessRuleProtection($true, $false)
foreach ($identity in @($owner, $system)) {
    $rule = [Security.AccessControl.FileSystemAccessRule]::new(
        $identity, 'FullControl', 'ContainerInherit, ObjectInherit', 'None', 'Allow')
    $acl.AddAccessRule($rule)
}
if (-not (Test-Path -LiteralPath $directory)) {
    # Windows PowerShell/.NET Framework creates the directory with the supplied ACL.
    [IO.Directory]::CreateDirectory($directory, $acl) | Out-Null
} else {
    Set-Acl -LiteralPath $directory -AclObject $acl
}
$actual = Get-Acl -LiteralPath $directory
$allowed = @($owner.Value, $system.Value)
if (-not $actual.AreAccessRulesProtected -or @($actual.Access | Where-Object {
    $_.AccessControlType -eq 'Allow' -and $_.IdentityReference.Translate([Security.Principal.SecurityIdentifier]).Value -notin $allowed
}).Count -gt 0) {
    throw 'Private directory permissions could not be verified.'
}
Write-Output 'Lesson private storage is ready. No token was generated or displayed.'
