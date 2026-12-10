# Builder base selection - 2026-12-10

Ubuntu 26.04 LTS replaces Debian trixie for the Linux cross-compilation
builder. This decision applies to build tools; the shipped application is a
Windows PE executable. A smaller image or fewer package matches alone does not
establish that embedded libraries are patched.

## Candidates and functional verification

| Candidate | Pinned base digest | Toolchain |
| --- | --- | --- |
| Ubuntu 26.04 | `sha256:a8417def3fc37c2d8cf513fe69ef871d415a45a27847779fae461c5047710edd` | MinGW GCC package `13.2.0-6ubuntu1+26.1`, CMake `4.2.3-2ubuntu2` |
| Alpine 3.25 | `sha256:69447917796609cfd4bc55d0e4989e311549510ca3c5ee4eb768e25dce5f78bc` | MinGW GCC `15.2.0-r0`, CMake `4.3.4-r0` |

Both candidates built the application and C++ test helpers with warnings as
errors, and produced a CPack ZIP. On Windows, each actual packaged executable
passed 207 CTest checks covering process modes, cmd, Windows PowerShell, pwsh,
Git Bash and file security. Two symbolic-link checks explicitly skipped because
the local token lacks that privilege. CI requires those checks to run, and must
also test the package produced by the selected builder after its CVE gate.

The Ubuntu package also passed all 16 optional Windows Terminal checks, using
separate windows that the test closes itself.

## Ubuntu: vendor patches verified

The selected builder installs all available distribution upgrades before its
toolchain. Its curl package is `8.18.0-1ubuntu2.8`; its upstream version alone
cannot identify the backported fixes. The official APT source package's active
`debian/patches/series` and referenced patch files were checked for:

- CVE-2026-11856
- CVE-2026-92388 (two patches)
- CVE-2026-86414
- CVE-2026-10536
- CVE-2026-9079
- CVE-2026-18924
- CVE-2026-8926

CMake dynamically links the installed libcurl and libarchive. The latter links
`libxml2-16` at `2.15.2+dfsg-0.1ubuntu0.3`, rather than Debian's older
`2.12.7+dfsg+really2.9.14` source. Ubuntu classifies this newer libxml2 release
as not affected by [CVE-2026-6653](https://ubuntu.com/security/CVE-2026-6653).
The candidate also contains libc6 `2.43-2ubuntu2.8`.

### CVE-2026-19931: conflicting applicability assessments

[Canonical](https://ubuntu.com/security/CVE-2026-19931) reports Not affected,
explaining that the proposed upstream fix was reverted and the behavior is
covered by the documented API contract. The [curl advisory](https://curl.se/docs/CVE-2026-19931.html)
identifies earlier releases as affected. There is no corresponding patch in
this Ubuntu source package. This is a vendor-assessment disagreement requiring
review, **not a verified code fix** or a project-approved exception.

The current container command configures local sources, builds them and creates
a local ZIP. It receives the version string, without authenticated HTTP or
Negotiate credentials; checkout disables credential persistence. This limits
the current exposure but does not prove the general-purpose library unaffected.
Do not add VEX, dismiss an alert or lower the scan threshold on this basis.

## Alpine: functional, but not security-qualified

The [stable CMake recipe](https://github.com/alpinelinux/aports/blob/408f26a49a3e0793f1dd411acb911a7206b1204c/main/cmake/APKBUILD)
uses `--no-system-curl`. CMake statically embeds [curl 8.18.0](https://github.com/Kitware/CMake/blob/v4.3.4/Utilities/cmcurl/include/curl/curlver.h).
The installed executable contains its libcurl version and HTTP proxy handling;
there is no separate curl APK to upgrade or necessarily identify in a package
scan. The [vendored proxy source](https://github.com/Kitware/CMake/blob/v4.3.4/Utilities/cmcurl/lib/cf-h1-proxy.c)
still handles a proxy CONNECT response with 401 origin authentication, the
branch removed by the [CVE-2026-86414 fix](https://github.com/curl/curl/commit/2956af6c7451029fb12c12f8166).

An apparently clean APK inventory would miss this confirmed unpatched bundled
component. Reconsider Alpine after updating/rebuilding CMake with patched curl
and explicitly inventorying embedded components. Its MinGW package is also in
`community`, whose [support ends at the next stable release](https://www.alpinelinux.org/releases/).
Ubuntu LTS base support is likewise not a blanket support guarantee for every
Universe toolchain package; continue checking actual vendor updates.

## Enforcement and remaining verification

Both CI image builds use `--pull --no-cache`: pulling a pinned base does not
invalidate an existing package-install layer. The application build scans the
same resulting image it uses for compilation and retains its image ID, package
versions and Grype JSON. The unchanged gate rejects HIGH/CRITICAL findings,
including unfixed ones. No scanner exception or risk acceptance is introduced.

The fresh Ubuntu CI scan and its packaged Windows test result must be reviewed
before merging. Local Grype database downloads failed with unexpected EOF;
local functional tests are not a substitute for that pending scan. The earlier
[Debian report](builder-cve-review.md) remains historical evidence, not the
current Ubuntu result. Distribution-specific matching and severity differences
must not be reported as proof that every disappearing CVE was patched.
