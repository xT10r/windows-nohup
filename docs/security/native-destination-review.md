# Native destination review - 2026-12-10

## Scope and disposition

The three results from `cpp/winnohup-native-file-destination` identify real data
flows, but the original query assigned HIGH severity without establishing an
unauthorized actor or dangerous operation. The executable is an explicit local
command launcher: it runs both file operations and the chosen command under
the calling Windows token, without a service endpoint, credential switch or
self-elevation. A caller already authorized to run an arbitrary command under
that token can perform the same file operations directly. This is a bounded
expected-functionality assessment, not permission for a privileged wrapper to
accept paths or commands from an untrusted actor.

| Flow | Actor and resource | Controls and disposition |
| --- | --- | --- |
| argv to `--output` | Invoking user selects a log file | Append only; local regular file; no reparsing; one hard link at open. Absolute and relative destinations are intentional CLI capabilities. No additional unauthorized write established in direct CLI usage. |
| argv to `--pidfile` | Invoking user selects a new PID file | Atomic exclusive creation before command startup, no replacement; same local-file boundary. Existing-file, hard-link and junction rejection tests verify no child starts. No additional unauthorized write established in direct CLI usage. |
| HOME/USERPROFILE to fallback `nohup.out` | Calling environment selects the fallback directory | The environment is caller-controlled, not an authenticated directory policy. The old fixed buffer truncated long paths and could create a different file: confirmed defect, now fixed by constructing the complete path before the same hardened open. Both environment variants have regressions that fail on the previous packaged binary. |

## Enforced checks

- Standard CodeQL `security-extended` checks remain enabled.
- The local blocking pack flags direct CreateFile/NtCreateFile/ZwCreateFile calls
  outside `wh_open_file`, except the exact constant NUL device used for standard
  handles. This is an architectural boundary check, not a blanket sanitizer.
- A second blocking predicate checks native creation dispositions even inside
  the reviewed opener, rejecting destructive or unknown dispositions. It accepts
  only FILE_CREATE and FILE_OPEN_IF, including an explicit conditional choice.
- CodeQL regression fixtures include safe operations, bypasses, destructive
  disposition, unknown disposition, and a destructive call inside the opener.
  Fixtures compile for extraction but never execute filesystem operations.
- The original path query, including its metadata and data-flow tracking, remains
  in a separate audit pack. CI analyzes the same finalized application database
  and retains SARIF for review; it is not uploaded as a confirmed vulnerability.
  Failure to execute this audit fails the job. No individual alert is manually
  dismissed, no severity threshold changes, and no standard query is disabled.

## Residual assumptions and limits

The selected command, working directory, HOME/USERPROFILE, local drive mapping
and destination directories must be trusted under the calling token. A service
or elevated integration accepting lower-trust input must authorize the command
and destination at its own boundary; this CLI is not that authorization service.
Neither a clean scan nor the wrapper name proves directory ownership or ACLs.
Mutation of the reviewed opener must continue to pass behavior-based security
regressions, including mandatory symbolic-link coverage in CI. PID write failure
after child startup remains a documented non-transactional failure.

The base-image CVE assessment is independent of these Windows file flows.
