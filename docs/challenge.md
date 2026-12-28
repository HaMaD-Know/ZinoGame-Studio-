# The 3-day challenge

In 800 Rush, choose **3-day challenge**. Each challenge has three roads. One opens each day and stays open until the end; then a new challenge begins by itself.

**Score.** Each road gives time points (10,000 for the target time, more when faster) plus skill points for drifting, tricks and driving cleanly. Hitting things and leaving the road cost skill points. Your best race on each road counts, and the three are added up. Everyone drives with the same engine and tyres.

**Ranks.** First is Champion, then Podium, Gold, Silver and Bronze. While racing you see the ghosts of up to three drivers just ahead of you.

**Admin.** The admin sees all players with their scores and every attempt, also the ones that were given up, with time, points, drifting, knocks and the kind of device. **Watch** plays a drive again. The admin can remove an attempt, block a player, limit the tries and start a new challenge.

## Where the scores are

| Where people play | Who shares one ranking | Who is admin |
|---|---|---|
| The game's page in Claude | People in your organization who have the page as Contributor | You and Editors: **Challenge admin** on the start page |
| Exported website, `.exe`, `.apk`, `.ipa` with a challenge server | Everyone | Whoever knows the admin key: open the website with `#admin` at the end |
| Exported without a server | Nobody: scores stay on the device. The challenge is off in the `.exe` | |

## A challenge server

It is one small file, `service/worker.js`. On Cloudflare (the free plan is enough to begin):

```sh
cd service
npx wrangler login
npx wrangler d1 create zino-challenge        # put the database_id it shows into wrangler.toml
npx wrangler secret put ADMIN_KEY            # think of a long key: it opens the admin page
npx wrangler deploy                          # shows the address, such as https://zino-challenge.you.workers.dev
```

Put that address into **Export game > Challenge server** and export the game again.

To try it on your own computer: `ADMIN_KEY=a-long-key node service/run.mjs`, with the address `http://localhost:8787`.

The server checks each race against its own clock, the target time and the recording, so simple cheating fails. It can't stop someone who changes the game itself: watch the best drives.

It keeps the racing name, a random player number, the car and the drives. No e-mail addresses and no passwords.

## In your own game

Roads and target times are in the project's `settings.challenge`; `studio/games/rush/challenge.ts` is the example. The server takes another game's roads from a `CHALLENGE` variable with the same JSON. The script functions are under [Recordings and online](scripting.md#recordings-and-online). After changing the rules in `studio/src/challenge.ts`, run `npm run service`.
