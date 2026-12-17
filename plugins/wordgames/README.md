# Anagrams

An anagram game for your channels, with points: the letters of a word appear mixed up, and whoever writes it first wins.

```
<bob> !anagram
<y2k> Anagram: K-E-C-T-O-R (6 letters, 60 seconds). The first one to write the word wins!
<carol> rocker?
<dave> rocket
<y2k> dave got it: ROCKET (9 s). Points: 3.
<bob> !anagram top
<y2k> Best in #xbnc: 1. dave (3), 2. carol (2), 3. bob (1)
```

## Usage

| Command | What it does |
| --- | --- |
| `!anagram` | Starts a round in the channel. Whoever writes the word first gets a point (upper case and accents do not matter). Also `!anagrama`. |
| `!anagram hint` | The first letter. Once per round. |
| `!anagram top` | The 5 best of the channel. |
| `!anagram stop` | Ends the round and tells the word. Only you. |
| `/msg *wordgames top #channel` | The 5 best of a channel, only for you. |
| `/msg *wordgames reset #channel` | Clears the points of a channel. |

If nobody gets it, the word is told when the time is up. There is one round at a time in each channel.

## Settings

| Setting | Default | What it does |
| --- | --- | --- |
| Channels | empty | Where it can be played, one per line. Empty: everywhere. |
| Seconds per round | 60 | From 20 to 300. |
| Extra command | empty | Besides `!anagram` and `!anagrama`. |
| Language of the words and answers | empty | Empty: your language in xBNC. Or `es` / `en`. |

## Limits

- Over 100 words in English and as many in Spanish, from 4 to 10 letters. Spanish words are shown without accents.
- Points are kept per channel in the plugin's store, so they stay after xBNC restarts. A round in progress is lost on a restart.
- It needs no internet.
