# Security model and review policy

`winnohup` executes a command with the caller's Windows identity and privileges.
It is a process launcher, not a sandbox or an authorization service. A service,
scheduled task or elevated wrapper must authorize both the command and file
destinations before accepting input from a less-trusted actor.

## Files opened by winnohup

- `--pidfile` exclusively creates a new file before starting the child. Existing
  files are never overwritten. Remove a stale PID file explicitly after checking
  ownership and whether the process is still running. There is no force-overwrite
  option. A destination-open failure returns 125 without starting the command.
- `--output` and automatic `nohup.out` append to a regular file, or create one.
  Existing file contents are preserved. Files with multiple hard links are
  rejected before any output is written.
- Native log and PID paths must resolve to a local drive. UNC paths, mapped
  network drives, device namespaces, alternate data streams and DOS device names
  are rejected. Relative paths, `..` and ordinary absolute local paths remain
  supported after Windows path normalization.
- A single `NtCreateFile` operation relative to a drive-root handle uses
  `OBJ_DONT_REPARSE` to reject filesystem reparse points in all remaining path
  components. A separate string check followed by an ordinary open would not
  protect against replacement between the check and use. No destructive file
  operation is performed before the file handle is validated.
- The drive mapping, environment, command and destination directory must still
  be trusted. These controls do not authorize an arbitrary user-selected path,
  verify file ownership, or protect data in a directory writable by an attacker.
  A hard-link count check describes the opened file at that instant, not future
  changes by another process. Use directories with suitable Windows ACLs,
  especially for elevated execution.

Shell redirection supplies already-open handles. `winnohup` preserves those
handles in foreground mode; their destination policy belongs to the shell or
wrapper. Native output pipes are dropped in detached mode to avoid waiting for
pipe EOF; use `--output` for persistent detached logging.

A PID write or flush can fail after successful creation and child startup, for
example on a full disk. The launcher reports failure and attempts to remove its
incomplete PID file using the same handle. The child may already be running;
failure after startup is not a transaction that rolls back the process.

## Security findings

Keep a finding open until its data flow and trust boundary have been reviewed.
Record the controlling actor, process identity, affected resource, prerequisites,
possible impact, evidence and regression coverage. A command-line source alone
does not establish either exploitability or safety: inspect implicit inputs such
as the working directory, environment and attacker-writable path components.

Fix confirmed defects and add behavior-based negative tests. A false-positive
disposition needs a concrete explanation of why the reported boundary cannot be
crossed in supported usage, with remaining assumptions stated. Risk acceptance
and alert dismissal are maintainer decisions. Do not suppress a query globally,
lower a severity threshold, or dismiss an alert solely to obtain green checks.

CodeQL analysis completing successfully does not mean its alerts are resolved.
Require CodeQL merge protection and mandatory CI checks on `main`. Configuring
these repository settings is separate from committing workflow files.
The desired main-branch policy is recorded in `.github/rulesets/main.json`:
require a PR, resolved review discussions and checks from their expected GitHub
Apps. No bypass actor is configured. It does not require an additional approval
from a second maintainer, so the repository owner can review their own changes.

The base branch currently has no CodeQL analysis. The policy therefore requires
the GitHub Advanced Security `CodeQL` check, in addition to the analysis job.
After `main` has a baseline analysis, add a native `code_scanning` ruleset rule
with the chosen alert severity thresholds; that rule requires base and head
analysis. Do not treat a missing baseline as a clean scan.

The standard C/C++ path-injection query does not model `NtCreateFile`.
The blocking local pack checks direct filesystem opens that bypass the reviewed
`wh_open_file` boundary (except literal NUL handles), and rejects native creation
dispositions other than atomic new-file creation or non-truncating open-or-create.
Positive and negative CodeQL fixtures check these predicates, including an
unsafe disposition inside the reviewed opener. Runtime security tests cover its
no-reparse, regular-file and exclusive PID creation contracts; the architectural
query alone does not prove those implementation properties.

The external-input-to-destination query is retained unchanged in
`.github/codeql-audit`. CI runs it against the same application database and
retains `native-destinations-audit.sarif` as a review artifact, rather than
uploading intentional CLI capabilities as confirmed HIGH vulnerabilities. Query
execution failure still fails CI. This query inventories flows; it does not
establish an unauthorized actor or a crossed trust boundary. The per-flow review
and remaining integration assumptions are recorded in
[the destination review](docs/security/native-destination-review.md).
Standard `security-extended` analysis and blocking severity rules are unchanged.

## Verification and supply chain

Native C++/WinAPI tests cover existing PID-file preservation, hard links, junctions,
symbolic links, read-only output and rejected namespaces, as well as valid create
and append operations. Local symbolic-link tests may explicitly skip when the
Windows privilege is unavailable; CI sets `WINNOHUP_REQUIRE_SYMLINK_TESTS=1` so
missing coverage fails instead. Junction tests require no symbolic-link privilege
and remain mandatory. Tests use private temporary directories and own their child
processes; they do not operate on system files or change machine security settings.

MSVC Debug/Release tests, CodeQL and MSVC native analysis run independently of
the Docker CVE gate. Packaged MinGW tests require a successfully built artifact.
Releases require all prerequisite jobs. Grype continues to block HIGH/CRITICAL
findings, including those without available fixes; scanner or database failures
are not a clean result. Retain the report, image ID and installed package list.

The Docker image is a build-time dependency. Its Linux packages are not embedded
in the Windows executable, but this does not justify ignoring toolchain findings.
Install available distribution security updates, rebuild, and rescan the actual
image. Record unfixed advisories and their applicability rather than automatically
accepting them. Successful tests do not establish absence of vulnerabilities.

Report suspected vulnerabilities privately using GitHub's private vulnerability
reporting if enabled. Otherwise contact the repository owner to establish a
private channel before sharing exploit details or sensitive data publicly.

References: [Windows object attributes](https://learn.microsoft.com/en-us/windows/win32/api/ntdef/ns-ntdef-_object_attributes),
[NtCreateFile](https://learn.microsoft.com/en-us/windows/win32/api/winternl/nf-winternl-ntcreatefile),
[GitHub merge protection](https://docs.github.com/en/code-security/how-tos/find-and-fix-code-vulnerabilities/manage-your-configuration/set-merge-protection).
