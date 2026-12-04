# Documentation toolchain

Use the built **CyDoc reader 0.2.0** checkout. Studio has a separate version and is not required. No package is downloaded by these commands.

```powershell
$env:CYDOC_ROOT = (Resolve-Path ../CyDoc).Path
node .CyDocBuild/build.mjs build
node .CyDocBuild/build.mjs check
```

Both commands write the export. The wrapper verifies `package.json` before invoking the local CyDoc CLI. Node.js 22+ is required for generation; reading the exported manual requires neither Node nor a server.

Edit `manual/en` first, then translate every page under `manual/fr`. Keep page IDs, explicit anchors, revisions and media IDs aligned. Keep API examples public and concise. Keep implementation listings, diagnostic records and private configuration out of the content roots.

Screenshots in `assets` must come from the actual application with demonstration projects. After updating the manual, rebuild the application to copy the complete `Documentation` folder beside the executable. Do not edit generated `DocData` files by hand.
