# Release signing and recovery

The alpha1 release workflow builds the **release** variant with the same pinned
native archive and host checks as the debug build. It uses the Android build
tools to align and sign the APK, verifies its certificate, package, version, ABI
and non-debuggable manifest, and publishes a GitHub prerelease with a checksum.

The bootstrap workflow is only for the first alpha1 release. Its key is
generated once on the runner and recovered by the owner with the separately
retained private recovery key. The public recovery certificate in this repo
cannot decrypt the recovery artifact. Never publish the signing key, password,
or private recovery key. The encrypted signing recovery artifact is retained
for 90 days; save it before it expires. If only publishing fails, rerun the
failed publish job rather than rebuilding/signing with a different key.

For subsequent releases, recover the original PKCS#12 signing key and
configure protected GitHub Actions secrets (or sign on a trusted build host).
Do not use the one-time bootstrap job to produce new versions. Preserve the
signing certificate for in-place updates.

Changing from the debug certificate to the release certificate prevents an
in-place install over the debug APK. Back up container data first. This alpha
is not a security sandbox and release signing does not guarantee Play Protect
approval. Physical device and security validation remain pending.
