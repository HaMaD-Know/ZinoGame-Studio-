// games/rush/challenge.ts
/** The roads of 800 Rush's challenge: a new one opens on each of the three days. Par: how many seconds three good laps take from the start. */
var CHALLENGE = {
	days: 3,
	levels: [
		{
			id: "ghat",
			name: "Misty Ghats",
			par: 168
		},
		{
			id: "fort",
			name: "Desert Fort",
			par: 178
		},
		{
			id: "neon",
			name: "Neon Nagar",
			par: 152
		}
	]
};
// src/challenge.ts
var DAY = 864e5;
/** Longest recording that is kept: about eight minutes of driving. */
var LONGEST = 2e5;
var num = (v, lo, hi) => {
	const n = Number(v);
	return Number.isFinite(n) ? Math.min(hi, Math.max(lo, n)) : lo;
};
var cleanName = (s) => String(s ?? "").normalize("NFKC").replace(/[^\p{L}\p{M}\p{N} _.-]/gu, "").replace(/\s+/g, " ").trim().slice(0, 16).trim();
/** Going faster is always worth more than tricks: at par, one second is about sixty points and a whole race of good sliding about ten seconds. */
var timePoints = (par, time) => Math.round(num(1e4 * par / time, 0, 2e4));
function skillPoints(s, time) {
	const slides = Math.min(s.drift, time * .4) * 30, tricks = Math.min(s.tricks, 800), clean = Math.max(0, 600 - s.hits * 75 - s.off * 40);
	return Math.round(slides + tricks + clean);
}
var rankTitle = (rank, of) => rank === 1 ? "Champion" : rank <= 3 ? "Podium" : rank <= Math.max(5, of * .1) ? "Gold" : rank <= Math.max(10, of * .35) ? "Silver" : "Bronze";
var Challenge = class {
	store;
	cfg;
	now;
	constructor(store, cfg, now = () => Date.now()) {
		this.store = store;
		this.cfg = cfg;
		this.now = now;
	}
	async settings() {
		const s = await this.store.get("challenge/settings");
		return {
			start: Date.UTC(2026, 0, 2),
			first: 1,
			tries: 0,
			blocked: {},
			...s
		};
	}
	when(s) {
		const long = this.cfg.days * DAY, k = Math.max(0, Math.floor((this.now() - s.start) / long)), begin = s.start + k * long;
		return {
			number: s.first + k,
			begin,
			end: begin + long,
			day: Math.min(this.cfg.levels.length, Math.floor(Math.max(0, this.now() - begin) / DAY) + 1)
		};
	}
	players() {
		return this.store.list("players");
	}
	bestOf(p, number) {
		return p.number === number ? p.best : {};
	}
	async table(s, number) {
		const rows = (await this.players()).filter(([id]) => !s.blocked[id]).map(([id, p]) => {
			const best = this.bestOf(p, number), all = Object.values(best).filter((b) => b.score > 0), old = p.past?.[number];
			return {
				rank: 0,
				id,
				name: p.name,
				score: old?.score ?? all.reduce((a, b) => a + b.score, 0),
				days: old?.days ?? all.length,
				title: "",
				car: p.car,
				color: p.color,
				tries: Object.values(best).reduce((a, b) => a + b.tries, 0),
				seen: p.seen,
				best
			};
		}).filter((r) => r.score > 0).sort((a, b) => b.score - a.score || a.name.localeCompare(b.name));
		rows.forEach((r, i) => {
			r.rank = i && rows[i - 1].score === r.score ? rows[i - 1].rank : i + 1;
			r.title = rankTitle(r.rank, rows.length);
		});
		return rows;
	}
	/** Moves a player to the running challenge; what they reached before stays in `past`. */
	turn(p, number) {
		if (p.number === number) return;
		const all = Object.values(p.best).filter((b) => b.score > 0);
		if (all.length) p.past = Object.fromEntries([...Object.entries(p.past ?? {}), [String(p.number), {
			score: all.reduce((a, b) => a + b.score, 0),
			days: all.length
		}]].slice(-10));
		p.number = number;
		p.best = {};
	}
	async handle(what, id, m) {
		const s = await this.settings(), w = this.when(s);
		if (s.blocked[id]) return { state: "blocked" };
		if (what === "name") return this.name(id, m, w.number, s);
		if (what === "begin") return this.begin(id, m, s, w);
		if (what === "finish") return this.finish(id, m, s, w);
		return this.status(id, s, w);
	}
	async status(id, s, w) {
		const [rows, me, last] = await Promise.all([
			this.table(s, w.number),
			this.store.get("players/" + id),
			w.number > 1 ? this.table(s, w.number - 1) : []
		]), best = me ? this.bestOf(me, w.number) : {};
		const show = (r) => ({
			rank: r.rank,
			name: r.name,
			score: r.score,
			days: r.days,
			title: r.title,
			car: r.car ?? "",
			color: r.color ?? "",
			me: r.id === id ? 1 : 0
		});
		const at = rows.findIndex((r) => r.id === id), top = rows.slice(0, 8);
		return {
			state: me?.name ? "ok" : "name",
			number: w.number,
			day: w.day,
			left: Math.max(0, Math.round((w.end - this.now()) / 1e3)),
			next: Math.max(0, Math.round((w.begin + w.day * DAY - this.now()) / 1e3)),
			limit: s.tries,
			name: me?.name ?? "",
			players: rows.length,
			rows: (at < 8 ? top : [...top.slice(0, 7), rows[at]]).map(show),
			me: at < 0 ? {
				rank: 0,
				score: 0,
				title: ""
			} : show(rows[at]),
			levels: this.cfg.levels.map((l, i) => ({
				id: l.id,
				name: l.name,
				open: i < w.day ? 1 : 0,
				opens: Math.max(0, Math.round((w.begin + i * DAY - this.now()) / 1e3)),
				score: best[l.id]?.score ?? 0,
				time: best[l.id]?.time ?? 0,
				tries: best[l.id]?.tries ?? 0,
				top: rows.reduce((a, r) => Math.max(a, r.best[l.id]?.score ?? 0), 0)
			})),
			last: last.slice(0, 3).map(show)
		};
	}
	async name(id, m, number, s) {
		const name = cleanName(m.name);
		if (name.length < 2) return {
			state: "name",
			problem: "Use at least two letters"
		};
		if ((await this.players()).some(([k, p]) => k !== id && p.name.toLowerCase() === name.toLowerCase())) return {
			state: "name",
			problem: "Someone already has this name"
		};
		const p = await this.store.get("players/" + id) ?? {
			name,
			number,
			best: {},
			seen: 0
		};
		this.turn(p, number);
		await this.store.set("players/" + id, {
			...p,
			name,
			seen: this.now()
		});
		return {
			problem: "",
			...await this.status(id, s, this.when(s))
		};
	}
	async begin(id, m, s, w) {
		const i = this.cfg.levels.findIndex((l) => l.id === m.level), p = await this.store.get("players/" + id);
		if (!p?.name) return {
			attempt: "",
			problem: "Choose a name first"
		};
		if (i < 0 || i >= w.day) return {
			attempt: "",
			problem: "This road is not open yet"
		};
		this.turn(p, w.number);
		const level = this.cfg.levels[i].id, best = p.best[level] ??= {
			score: 0,
			time: 0,
			id: "",
			tries: 0
		};
		if (s.tries && best.tries >= s.tries) return {
			attempt: "",
			problem: "No tries left on this road"
		};
		best.tries++;
		p.seen = this.now();
		p.car = String(m.car ?? "").slice(0, 20);
		p.color = /^#[0-9a-f]{6}$/i.test(String(m.color)) ? String(m.color) : "#c3121a";
		const attempt = this.now().toString(36) + "-" + Math.random().toString(36).slice(2, 8);
		await this.store.set(`players/${id}/attempts/${attempt}`, {
			number: w.number,
			day: w.day,
			level,
			began: this.now(),
			car: p.car,
			color: p.color,
			from: String(m.from ?? "web").slice(0, 12)
		});
		await this.store.set("players/" + id, p);
		const others = (await this.players()).filter(([k, q]) => k !== id && !s.blocked[k] && this.bestOf(q, w.number)[level]?.score > 0).map(([k, q]) => ({
			k,
			q,
			b: q.best[level]
		})).sort((a, b) => a.b.score - b.b.score);
		const above = others.filter((o) => o.b.score > best.score), near = best.score ? above.slice(0, 3) : above.slice(-3), ghosts = [];
		for (const o of near.length ? near : others.slice(-3)) {
			const run = await this.store.get(`players/${o.k}/runs/${o.b.id}`);
			if (run) ghosts.push({
				name: o.q.name,
				car: o.q.car ?? "",
				color: o.q.color ?? "",
				score: o.b.score,
				time: o.b.time,
				run: run.run
			});
		}
		return {
			attempt,
			problem: "",
			ghosts
		};
	}
	async finish(id, m, s, w) {
		const key = String(m.attempt ?? ""), path = `players/${id}/attempts/${key}`;
		if (!/^[a-z0-9]+-[a-z0-9]+$/.test(key)) return { problem: "This race was not started here" };
		const a = await this.store.get(path), p = await this.store.get("players/" + id);
		if (!a || a.ended || !p) return { problem: "This race was already counted" };
		const level = this.cfg.levels.find((l) => l.id === a.level), now = this.now(), run = String(m.run ?? "").slice(0, LONGEST);
		if (m.gaveUp) {
			await this.store.set(path, {
				...a,
				ended: now,
				left: true
			});
			return { problem: "" };
		}
		const time = num(m.time, 0, 3600), length = Math.max(0, Math.floor((run.length - 3) * 3 / 4 / 17) - 1) * .1;
		if (time < level.par * .55 || time * 1e3 > now - a.began + 3e3 || Math.abs(length - time) > 2.5 || !run.startsWith("z1:")) return { problem: "This time could not be checked, so it does not count" };
		const skill = {
			drift: num(m.drift, 0, time),
			tricks: num(m.tricks, 0, 5e3),
			hits: num(m.hits, 0, 999),
			off: num(m.off, 0, time)
		};
		const t = timePoints(level.par, time), k = skillPoints(skill, time), score = t + k;
		await this.store.set(`players/${id}/runs/${key}`, { run });
		await this.store.set(path, {
			...a,
			ended: now,
			time,
			timePoints: t,
			skillPoints: k,
			score,
			skill,
			laps: String(m.laps ?? "").replace(/[^\d. ]/g, "").slice(0, 60)
		});
		const before = (await this.table(s, w.number)).find((r) => r.id === id)?.rank ?? 0, best = p.number === a.number ? p.best[a.level] : void 0;
		let record = 0;
		if (best && a.number === w.number && score > best.score) {
			Object.assign(best, {
				score,
				time,
				id: key
			});
			record = 1;
		}
		p.seen = now;
		await this.store.set("players/" + id, p);
		return {
			...await this.status(id, s, this.when(s)),
			problem: a.number === w.number ? "" : "The challenge ended before you finished",
			done: {
				score,
				time: t,
				skill: k,
				record,
				before
			}
		};
	}
	async admin(what, m) {
		const s = await this.settings(), w = this.when(s), id = String(m.player ?? ""), key = String(m.attempt ?? "");
		if (what === "overview") {
			const number = Number(m.number) || w.number, rows = await this.table(s, number), names = Object.fromEntries((await this.players()).map(([k, p]) => [k, p]));
			const quiet = Object.entries(names).filter(([k]) => !s.blocked[k] && !rows.some((r) => r.id === k)).map(([k, p]) => ({
				rank: 0,
				id: k,
				name: p.name,
				score: 0,
				days: 0,
				title: "",
				car: p.car,
				tries: Object.values(this.bestOf(p, number)).reduce((a, b) => a + b.tries, 0),
				seen: p.seen,
				best: this.bestOf(p, number)
			}));
			return {
				now: this.now(),
				number: w.number,
				shown: number,
				begin: w.begin,
				end: w.end,
				day: w.day,
				tries: s.tries,
				levels: this.cfg.levels,
				rows: [...rows, ...quiet],
				blocked: Object.keys(s.blocked).map((k) => ({
					id: k,
					name: names[k]?.name ?? s.blocked[k]
				}))
			};
		}
		if (what === "attempts") return { attempts: (await this.store.list(`players/${id}/attempts`)).map(([k, a]) => ({
			id: k,
			...a
		})).sort((a, b) => b.began - a.began) };
		if (what === "run") return {
			run: (await this.store.get(`players/${id}/runs/${key}`))?.run ?? "",
			attempt: await this.store.get(`players/${id}/attempts/${key}`)
		};
		if (what === "remove") {
			const p = await this.store.get("players/" + id), a = await this.store.get(`players/${id}/attempts/${key}`);
			await this.store.del(`players/${id}/runs/${key}`);
			await this.store.del(`players/${id}/attempts/${key}`);
			if (p && a && p.best[a.level]?.id === key) {
				const next = (await this.store.list(`players/${id}/attempts`)).filter(([, b]) => b.number === p.number && b.level === a.level && b.score).sort((x, y) => y[1].score - x[1].score)[0];
				Object.assign(p.best[a.level], next ? {
					score: next[1].score,
					time: next[1].time,
					id: next[0]
				} : {
					score: 0,
					time: 0,
					id: ""
				});
				await this.store.set("players/" + id, p);
			}
			return {};
		}
		if (what === "block") {
			const blocked = { ...s.blocked };
			if (m.on) blocked[id] = (await this.store.get("players/" + id))?.name ?? "?";
			else delete blocked[id];
			await this.store.set("challenge/settings", {
				...s,
				blocked
			});
			return {};
		}
		if (what === "tries") {
			await this.store.set("challenge/settings", {
				...s,
				tries: Math.round(num(m.tries, 0, 1e3))
			});
			return {};
		}
		if (what === "restart") {
			await this.store.set("challenge/settings", {
				...s,
				start: this.now(),
				first: w.number + 1
			});
			return {};
		}
		throw new Error("Unknown request");
	}
};
// ../service/worker.ts
/** The challenge server of a game, for Cloudflare Workers with a D1 database. `run.mjs` runs the same on any computer with Node. */
/** Which roads the challenge has. A CHALLENGE variable with the same shape replaces it, for other games. */
var GAME = CHALLENGE;
var made;
var prepared = (env) => made ??= env.DB.prepare("CREATE TABLE IF NOT EXISTS docs (parent TEXT NOT NULL, name TEXT NOT NULL, json TEXT NOT NULL, PRIMARY KEY (parent, name)) WITHOUT ROWID").run().catch((e) => {
	made = void 0;
	throw e;
});
var split = (p) => [p.slice(0, p.lastIndexOf("/")), p.slice(p.lastIndexOf("/") + 1)];
var store = (env) => ({
	get: async (p) => {
		const r = await env.DB.prepare("SELECT json FROM docs WHERE parent = ? AND name = ?").bind(...split(p)).first();
		return r ? JSON.parse(r.json) : void 0;
	},
	set: async (p, v) => {
		await env.DB.prepare("INSERT INTO docs (parent, name, json) VALUES (?, ?, ?) ON CONFLICT (parent, name) DO UPDATE SET json = excluded.json").bind(...split(p), JSON.stringify(v)).run();
	},
	del: async (p) => {
		await env.DB.prepare("DELETE FROM docs WHERE parent = ? AND name = ?").bind(...split(p)).run();
	},
	list: async (p) => (await env.DB.prepare("SELECT name, json FROM docs WHERE parent = ?").bind(p).all()).results.map((r) => [r.name, JSON.parse(r.json)])
});
var hash = async (s) => [...new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(s)))].map((b) => b.toString(16).padStart(2, "0")).join("");
/** At most `most` requests a minute from one address, so nobody can fill the database or guess the admin key. */
var calls = /* @__PURE__ */ new Map();
function tooMany(key, most) {
	const now = Date.now(), c = calls.get(key);
	if (calls.size > 5e3) calls.clear();
	if (!c || now - c.at > 6e4) {
		calls.set(key, {
			at: now,
			n: 1
		});
		return false;
	}
	return ++c.n > most;
}
var reply = (body, status = 200) => new Response(JSON.stringify(body), {
	status,
	headers: {
		"content-type": "application/json; charset=utf-8",
		"cache-control": "no-store",
		"access-control-allow-origin": "*",
		"access-control-allow-headers": "content-type"
	}
});
var worker_default = { async fetch(req, env) {
	if (req.method === "OPTIONS") return reply({});
	if (req.method !== "POST") return reply({
		ok: true,
		about: "Zino challenge server. Put this address into the game in Zino Studio."
	});
	const from = req.headers.get("cf-connecting-ip") ?? "";
	if (tooMany(from, 90)) return reply({ problem: "Too many requests. Wait a minute" }, 429);
	const text = await req.text();
	if (text.length > 26e4) return reply({ problem: "Too long" }, 413);
	let m;
	try {
		m = JSON.parse(text);
	} catch {
		return reply({ problem: "Not a request" }, 400);
	}
	if (!m || typeof m !== "object") return reply({ problem: "Not a request" }, 400);
	try {
		await prepared(env);
		const c = new Challenge(store(env), env.CHALLENGE ? JSON.parse(env.CHALLENGE) : GAME), what = String(m.do ?? "");
		if (what.startsWith("admin:")) {
			if (!env.ADMIN_KEY || env.ADMIN_KEY.length < 8) return reply({ problem: "This server has no admin key yet. Set ADMIN_KEY to at least 8 letters" }, 401);
			if (await hash(String(m.key ?? "")) !== await hash(env.ADMIN_KEY)) return tooMany("key " + from, 8) ? reply({ problem: "Too many wrong keys. Wait a minute" }, 429) : reply({ problem: m.key ? "This is not the right key" : "Type the key you chose for this server" }, 401);
			return reply(await c.admin(what.slice(6), m));
		}
		const who = String(m.who ?? "");
		if (!/^[0-9a-f]{32}$/.test(who)) return reply({ problem: "Who is asking?" }, 400);
		return reply(await c.handle(what, (await hash(who)).slice(0, 24), m));
	} catch (e) {
		console.error(e);
		return reply({ problem: "The challenge server has a problem. Try again later" }, 500);
	}
} };
export { worker_default as default };
