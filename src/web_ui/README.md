# GXDE AI See Web UI build

The CMake build installs the locked dependencies with `npm ci` and bundles this
frontend. Use Node.js 20.19 (20.x) or a recent supported LTS release.

TypeScript 6.0.3 is kept as the portable JavaScript type checker. TypeScript 7
requires native compiler packages that are unavailable on targets such as i386.

For architectures without prebuilt native packages (including LoongArch64),
`@rolldown/binding-wasm32-wasi` provides Rolldown's automatic WASM fallback.
Keep its exact version and the `rolldown` override in `package.json` in sync.
Lightning CSS uses the official `lightningcss-wasm` Node implementation through
an npm alias, so CSS minification also works without native bindings.

To check the portable build on a machine that normally uses native Rolldown:

```sh
npm ci --no-audit --no-fund
NAPI_RS_FORCE_WASI=error NAPI_RS_ENFORCE_VERSION_CHECK=1 npm run build
```

This is a build-time change; it does not add WASM modules to the app's WebView
or change the Debian 13 / Qt 6.8 requirements.
