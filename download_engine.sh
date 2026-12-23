#!/bin/bash

# usage:
# ./download_engine.sh
# or
# ./download_engine.sh 3.35.1

set -e

if [ $# -eq 1 ]; then
    ENGINE_VERSION="$1"
else
    ENGINE_VERSION=`flutter --version | grep -oP '^Flutter \K[^\s]+'`
fi

echo "Fetching engine version ${ENGINE_VERSION}..."

# When piped, the fields are: title, type, tag and date. The default limit is 30.
RELEASE_TAG=`gh release list --repo ardera/flutter-ci --limit 1000 | awk -F'\t' -v version="$ENGINE_VERSION" '$1 == version {print $3}'`

if [ -z "$RELEASE_TAG" ]; then
    echo "Error: Could not find release tag for engine version ${ENGINE_VERSION}. Maybe run: gh auth login"
    exit 1
fi

echo "Release tag is ${RELEASE_TAG}"

mkdir -p engine_binaries/rel
mkdir -p engine_binaries/dbg_unopt

gh release download $RELEASE_TAG -p engine-x64-generic-debug_unopt.tar.xz --repo ardera/flutter-ci
gh release download $RELEASE_TAG -p engine-x64-generic-release.tar.xz --repo ardera/flutter-ci

tar xvf engine-x64-generic-debug_unopt.tar.xz
mv libflutter_engine.so engine_binaries/dbg_unopt

tar xvf engine-x64-generic-release.tar.xz
mv libflutter_engine.so engine_binaries/rel

rm engine-x64-generic-debug_unopt.tar.xz
rm engine-x64-generic-release.tar.xz
