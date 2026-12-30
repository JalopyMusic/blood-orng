# ORNG

Audio development libraries written in [Blood](https://github.com/anomalyco/blood) by Jalopy Music.

## Save and restore audio engine state

[`orng.state`](pkg/state/packet.blood) wraps a payload with its schema, sample rate and engine revision. Opening a packet with the wrong revision fails before the caller replaces any live state. The library has no package dependencies or network calls.

[Read the six executable tests](pkg/state/packet_tests.blood) for the public API, error cases and exact version 1 bytes.

### Run the checks

Download the [Blood 0.0.28 archive](https://github.com/anomalyco/blood/releases/tag/v0.0.28) for your platform. Extract the whole archive and add its directory to your PATH so `blood` stays beside `std-store`. You also need Git on your PATH.

On Apple silicon with macOS 15 or later, install Xcode Command Line Tools with `xcode-select --install` if needed. On Linux, native tests need Clang 16 or newer. On Debian 13 or Ubuntu 24.04 (with Universe enabled), run `sudo apt install clang lld`.

```sh
git clone https://github.com/JalopyMusic/blood-orng.git
cd blood-orng
blood check --offline --frozen
blood lint --frozen
blood test --engine native --offline --frozen
```

If the Mac linker reports `unknown architecture` for `arm64e.x1` with standalone Command Line Tools, retry with `SDKROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk blood test --engine native --offline --frozen`.

### Use the package

Blood requires local dependencies to share a workspace. For an app in `app/`, copy `pkg/state` into your workspace at `pkg/state` and keep the MIT license with it. Include both paths in `workspace.blood`, for example `Workspace { members: ["app", "pkg/state"], toolchain: "0.0.28" }`. From `app/`, run `blood pkg add ../pkg/state --offline`.

Use a nonzero schema and sample rate, and assign 32 revision bytes that identify your engine. The all-zero revision is invalid.

1. Call `orng.state.seal` on a control thread. It allocates an owned packet.
2. Call `orng.state.open` with the expected key. The returned slice borrows the packet.
3. Decode into a candidate. Validate it before replacing the live state. Keep the old state on any failure.

The checksum detects accidental damage. It does not authenticate data. Keep serialization and validation outside the audio callback.

## Contributing

Reproduce the behavior with a small caller and include the Blood version and operating system. Use synthetic input. Keep private projects, recordings, personal paths and account details out of public reports and commits.

[MIT license](LICENSE)
