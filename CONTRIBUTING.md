# Contributing

Thanks for wanting to add or improve a plugin. *[Español](CONTRIBUTING.es.md)*

## A new plugin

1. Open an issue first describing what it does, so we can agree on the name and the commands before you write it.
2. Create `plugins/<id>/` with:
   - `<id>.c`: the plugin, in C with the SDK in `sdk/` (the one of the xBNC version in `sdk/VERSION`) and the helpers in `common/xp.h`. The 18 official plugins in [x-bnc/xbnc](https://github.com/x-bnc/xbnc/tree/main/sdk/c/examples) are good examples.
   - `<id>.json`: the manifest, in English with its Spanish translation (`translations.es`: name, description, usage, and the label and help of every setting).
   - `README.md` and `README.es.md`: what it does, an example, its commands, its settings and its limits.
   - `tests/tests/<id>.rs`: tests that run it in xBNC's sandbox (see the other plugins).
3. `make check` and `cd tests && cargo test` must pass, with no warnings.

The id is 1–32 characters `a-z 0-9 _ -`, starting with a letter. It cannot be `status`, `notes`, `watch`, `events`, `xbnc`, `bnc`, `plugin` or `plugins`, nor the id of an official plugin.

## Rules every plugin follows

- **Answers in English and Spanish**, following the user's language in xBNC (setting `lang`, with `u_lang()`).
- **Only what it needs.** Ask only for the permissions it uses. With `http`, list the exact sites in `http_domains` and use the minimum queries (spread them over the timer, respect `interval`).
- **Never floods a channel:** a few lines at most per event, limits per person or channel where people can trigger it.
- **Never stores secrets** and never sends anything of the user anywhere except to the sites it lists for its job.
- **Safe with any input:** lengths checked, no unbounded loops on what people write.
- Examples use the channels `#xbnc` and `#xbnc-dev` and the networks `irc.example.org` / `irc.ejemplo.org`.

## Changing a plugin

Raise its `version` in `<id>.json` (x.y.z) and describe the change in the pull request. A published version is never replaced.

## License

Contributions are accepted under the [Apache-2.0](LICENSE) license.
