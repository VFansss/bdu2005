// hell2k's video code looks for the browser's `window`. Node has none: without video support is enough.
globalThis.window ??= {};
