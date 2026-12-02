# NopeUI Docs

This directory holds the documentation that ships alongside the SDK. It is the
`NopeUI Docs` delivery artifact; the Gallery, the Designer, and the SDK are the
other three.

## Contents

- `getting-started.md`: prerequisites, the package layout, and the first window
- `compatibility.md`: the supported matrix and the limits behind each entry

## Versioning

Docs carry the same version as the SDK they describe. When the SDK version in
`src/base/version.cpp` changes, this directory is updated in the same commit
range, so a reader never sees instructions for a version they do not have.

## Status

Skeleton. The getting-started guide and the compatibility matrix are written;
the API reference is generated later, once the public headers stop moving.
