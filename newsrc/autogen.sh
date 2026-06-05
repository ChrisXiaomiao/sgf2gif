#!/bin/sh
# Autotools bootstrap script - generates configure from configure.ac

set -e

echo "Generating build system with autotools..."

# Create build-aux directory if it doesn't exist
mkdir -p build-aux

# Run autoreconf to generate configure
if which autoreconf >/dev/null 2>&1; then
    autoreconf --install --force --symlink
else
    echo "Error: autoreconf not found. Please install autotools."
    exit 1
fi

echo ""
echo "Configuration generated. Run './configure' to create Makefiles."
echo "Then run 'make' to build."
