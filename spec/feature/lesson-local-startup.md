# Local lesson startup

PR 3827 was merged and the canonical Release executable built successfully, but
Excubitor startup failed because `ODEUM_LESSON_CONSOLE_TOKEN_FILE` was unset.
The service-owned catalog now supplies `.lesson-private/console.token` in the
canonical Odeum checkout. This is a generated local operator credential, not a
checked-in secret. The directory is ignored by Git.

Before the first Windows start, run the merged script from the canonical checkout
with Windows PowerShell 5.1:

```powershell
powershell.exe -NoProfile -File native/lesson/setup-private-storage.ps1
```

The script does not start a process or contact a network endpoint. It creates only
the dedicated storage directory with a protected inheritable DACL granting the
current service user and SYSTEM full access. It refuses worktrees and reparse
points. Run it as the same user that Excubitor uses for the lesson process.
The service creates/rotates the token on startup; do not print it in logs or copy
it into the catalog. Existing directories are restricted without deleting files.

On POSIX, create the same `.lesson-private` directory as the service user with
mode 0700 before startup; the existing token writer applies mode 0600 to the file.
Do not weaken permissions to resolve a user mismatch.

Build and start only the canonical checkout. Use a Concordia testing claim and
Excubitor HTTP control for startup/stop, then verify `/health`, `/lesson`, the
classroom assets and both new preparation-sheet downloads. Service acceptance,
HTTP verification and visual classroom rehearsal are separate completion criteria.

No new package, installation hook, transitive dependency or external connection
is introduced. Existing OS ACL APIs provide directory protection; no cryptography
or protocol implementation is replaced. This configuration change does not claim
that the live classroom or operator interaction has already been verified.
