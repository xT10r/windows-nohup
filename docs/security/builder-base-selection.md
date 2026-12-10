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

## Enforcement and CI verification

Both CI image builds use `--pull --no-cache`: pulling a pinned base does not
invalidate an existing package-install layer. The application build scans the
same resulting image it uses for compilation and retains its image ID, package
versions and Grype JSON. The unchanged gate rejects HIGH/CRITICAL findings,
including unfixed ones. No scanner exception or risk acceptance is introduced.

[CI run 48439029903](https://github.com/xT10r/windows-nohup/actions/runs/48439029903)
qualified commit `207e133170f4bdc86904ee491715b3ec8c9f1090`. Artifact
`builder-cves` (ID 16350469660) contains the scan and 139-package dpkg inventory.
Grype 0.122.1 recognized Ubuntu 26.04, using a valid database built on
2026-12-09 at 06:24:53 UTC. It reported **0 CRITICAL, 0 HIGH, 183 MEDIUM,
37 LOW and 1 NEGLIGIBLE** matches across its 150 catalogued components.
The nine original Critical CVE IDs do not appear as matches.

The builder's recorded Docker ID is
`sha256:2dbed760613d6d5088170ad83ec2fd67ae64cac2a646d6ab207b422027708ec5`.
BuildKit logs identify this as the OCI manifest-list digest. The same logs
record the exported configuration digest
`sha256:3aa802fe3b16bf0ab5edd8532b90ede22c799e74409b82968a811c9b025a5c16`,
which is the image ID in Grype's Docker-export representation. These identify
different levels of the same build, not interchangeable digest values.

The actual Ubuntu-built release ZIP passed **209/209** packaged Windows tests,
including both symbolic-link cases, with no skips. Native MSVC Debug/Release
also passed all 209 cases and repeated 208 process/shell/security cases twice.
MSVC analysis, workflow/changelog validation and CodeQL query execution passed.
The separate CodeQL alert verdict remains blocked on the three native file
input flows requiring contextual review; this base change does not resolve them.

This is not a vulnerability-free image. Seven CVEs from the previous
HIGH/CRITICAL set remain as 24 MEDIUM package matches under Ubuntu's feed:
CVE-2026-102010, CVE-2026-141595, CVE-2026-141596, CVE-2026-54369,
CVE-2026-54370, CVE-2026-78410 and CVE-2026-95619. Distribution-specific
severity differences must not be presented as seven verified code fixes.

Remaining findings include GO-2026-6859 in the base image's unmanaged
`/usr/bin/pebble` (Go 1.27.3; upstream fixes include 1.27.4). The package
upgrade cannot rebuild this embedded runtime; follow the base-image update.
Grype also reports coreutils fixes against the transitional `coreutils`
package version `9.5-1ubuntu2+0.0.0~ubuntu25`. The image actually installs
`gnu-coreutils` `9.7-3ubuntu2.1` and `rust-coreutils` `0.10.0-1ubuntu2~26.04.1`;
`cp --version` identifies GNU 9.7, while `ls --version` identifies uutils 0.10.0.
Review applicability per command/component rather than replacing packages or
suppressing those matches solely to change the score. These findings remain
visible and have no project waiver.

Local Grype database downloads failed with unexpected EOF; the result above
comes from CI, not a claimed successful local scan. The earlier
[Debian report](builder-cve-review.md) remains historical evidence.
