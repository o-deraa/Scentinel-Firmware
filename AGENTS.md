# Agent instructions — Scentinel-Firmware
Read PROJECT.md, docs/ROADMAP.md and docs/DEVICE_PROTOCOL.md before work. This is a P0 draft; inspect existing repo and git status first. Preserve user changes; never force push, commit secrets, claim tests not run, or modify the other repo without coordination. Keep protocol identical across repositories. No unverified pin mapping or live actuation. SVM only for ML classification. Synthetic data explicitly labeled and segregated. Make small phase-scoped changes and report actual tests, blockers, modified files, and next steps. Stop at phase boundary. Do not start later phases without user approval.

## Hybrid deployment rules
- Two configurations exist: LOCAL (SQLite, local model files, dev auth) and HYBRID (Supabase PostgreSQL, private bucket, Supabase JWT). Configuration is environment only; never fork application code for an environment.
- Credentials never enter source. Backend reads environment variables; firmware reads include/scentinel_secrets.h (gitignored). include/scentinel_secrets.example.h documents the keys.
- Dev auth (`SCENTINEL_ALLOW_DEV_AUTH=1`) is for localhost only. It must be 0 before any LAN share, Vercel deploy or tunnel activation.
- The tunnel is transport, not authentication. Do not activate a public tunnel before the auth tests pass.
- TLS certificate verification is never disabled on the device. HTTPS without a CA fails loudly instead of falling back.
- Synthetic and physical data stay separated, including model artifacts and evaluation metrics.
- Physical actuation remains disabled in every environment; the alarm is virtual and versioned.
- Supabase frontend auth uses the publishable key; the secret key never reaches the browser.
- Backend auth is JWKS-only. A shared JWT secret is a test fixture and must be absent from any hybrid configuration.
- Session Pooler on port 5432 is the supported database mode; the transaction pooler is refused by configuration validation.
