# GitHub

GitHub activity in your channels, and quick looks at repositories, issues and pull requests.

```
<y2k> [x-bnc/xbnc] y2k published release v1.1.4: xBNC 1.1.4 — https://github.com/x-bnc/xbnc/releases/tag/v1.1.4
<y2k> [x-bnc/xbnc] bob opened issue #12: Crash on /list — https://github.com/x-bnc/xbnc/issues/12
<y2k> [x-bnc/xbnc] carol merged pull request #13: Fix /list — https://github.com/x-bnc/xbnc/pull/13
<y2k> [x-bnc/xbnc] y2k pushed 3 commits to main: "Fix the panel chat" — https://github.com/x-bnc/xbnc/commits/main
<bob> !gh x-bnc/xbnc
<y2k> [x-bnc/xbnc] xBNC: modern IRC bouncer written in Rust, with a web panel. — ★ 2, 0 forks, 3 open issues, Rust — https://github.com/x-bnc/xbnc
```

## Use

1. In the panel, in the plugin's settings, write the repositories in **Repositories**: one per line, channel and repository, for example `#xbnc-dev x-bnc/xbnc`.
2. The new activity of each repository is posted in its channel: releases, issues, pull requests and pushes (stars and forks if you turn them on). The first check only remembers where each repository is, so nothing old is posted. At most 4 lines per check, and a link to the rest.

| Command | What it does |
| --- | --- |
| `!gh owner/repo` | The repository: description, stars, forks, open issues, language. Also `!github`. |
| `!gh owner/repo#12` | An issue or pull request: state, title, author, comments. |
| `!gh #12` | The same, in the first repository set for the channel. |
| `/msg *github list` | The repositories and their last error, if any. |
| `/msg *github check` | Checks them now. |
| `/msg *github owner/repo#12` | Answers only to you. |

## Settings

| Setting | Default | What it does |
| --- | --- | --- |
| Repositories | empty | One per line: `#channel owner/repo`. Up to 10. |
| Minutes between checks | 10 | 5 to 1440. |
| New releases / Issues / Pull requests / Pushes | on | What is posted. |
| Stars and forks | off | Busy repositories get many. |
| Answer !gh in private messages | on | Off: only in channels. |
| Extra command | empty | Besides `!gh` and `!github`. |
| Language of the answers | empty | Empty: your language in xBNC. Or `es` / `en`. |

## Limits

- It connects only to `api.github.com`. A superadministrator approves that site the first time (*Plugins → Sites it may connect to*).
- GitHub allows **60 queries an hour per server address** without signing in, for every plugin and program on that server together. Each check of a repository is one query: 5 repositories every 5 minutes, or 10 every 10. When GitHub says the limit is reached, the plugin waits 10 minutes.
- Public repositories only. In channels, `!gh` answers at most once every 5 seconds.
