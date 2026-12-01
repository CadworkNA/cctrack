# Security

To report a vulnerability, use **Report a vulnerability** on the repository's
[Security tab](https://github.com/CadworkNA/cctrack/security/advisories/new): the report stays private until a fix
is released. Please do not open a public issue for it.

Reports are acknowledged within 5 business days. Fixes go into the next release; older releases are not updated.

Each release lists the SHA-256 of its downloads in `SHA256SUMS`. The Windows programs and setup are signed by Cadwork
Informatique Inc.; the macOS app is signed with a Developer ID and notarised by Apple.

Releases after 0.7.0 also carry `cctrack-<version>.sigstore.json`: a Sigstore attestation that this repository's
release workflow built the three downloads. To check a download against it with the
[GitHub CLI](https://cli.github.com):

```sh
gh attestation verify cctrack-<version>-setup.exe --owner CadworkNA --bundle cctrack-<version>.sigstore.json
```
