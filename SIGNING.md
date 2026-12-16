# Release procedure

The published [code signing policy](README.md#code-signing-policy) applies to this workflow. The existing v1.0.0 release is unsigned. The next candidate is 1.0.1.

## One-time setup

1. Enable MFA for GitHub and SignPath. Review the [Foundation conditions](https://signpath.org/terms) and [apply](https://signpath.org/apply) for **HDR Toggle** using https://github.com/NitrogenSulfide/hdr-toggle and the MIT license.
2. After acceptance, follow the [GitHub integration guide](https://docs.signpath.io/trusted-build-systems/github). Restrict the trusted build source to this repository, the Windows build workflow and the main branch. Use GitHub-hosted runners. Require manual approval by NitrogenSulfide. Grant the submitter token submission rights only.
3. Configure the default artifact as a ZIP with a single root file named HdrToggle.exe. Require Authenticode signing with timestamping. Enforce ProductName = HDR Toggle and ProductVersion matching the release in version.rc. Review these constraints with the Foundation.
4. In GitHub Actions settings, add SIGNPATH_ORGANIZATION_ID, SIGNPATH_PROJECT_SLUG and SIGNPATH_SIGNING_POLICY_SLUG as [repository variables](https://github.com/NitrogenSulfide/hdr-toggle/settings/variables/actions) using the assigned values. Store SIGNPATH_API_TOKEN as an [Actions secret](https://github.com/NitrogenSulfide/hdr-toggle/settings/secrets/actions). Never commit it.

## For each release

- Update the numeric and string versions in version.rc together. Review the code and workflow changes before merging to main.
- Open [Windows build](https://github.com/NitrogenSulfide/hdr-toggle/actions/workflows/windows.yml), choose Run workflow on main and select the signing checkbox. Normal pushes only build the unsigned artifact.
- In SignPath, check the repository, commit, workflow, version and executable before manually approving within one hour.
- Download signed-x64 after verification succeeds. Verify the signature, timestamp and checksum locally and test the signed build. Publish only the verified executable and its matching SHA256SUMS.txt against the exact workflow commit. Link the code signing policy in the release notes. Keep earlier unsigned releases labeled.
