# Changelog

Changes relevant to users of ctuff are documented here. For changes to the codebase and build infrastructure, see [CHANGELOG-DEV.md](CHANGELOG-DEV.md).

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Changed

- Global and command-specific options can now appear before or after the command, including between positional arguments. Positional arguments remain command-specific and must follow the command.
- `ctuff <command> --help` now prints help for that command; `ctuff --help` prints global help. Use `--` to stop option parsing, and `ctuff run -- ...` to pass arguments to the built executable.

### Removed

- Removed the bundled argparse dependency.
