// Domain: declarative-screen
// 見本のサービス。Concordia の契約 cc-front/1 の答えの形だけを写した作り物で、どこにもつながらない。
// 本物につなぐ時は、これを消して linkByFront(ccFront, …) に替える。
"use strict";

// operations は操作の一覧 (monad/interface/concordia.operations.json)。個人の画面 (own でない時) には、human の操作と fronts.list を出さない
function sampleService({ own = true, operations }) {
  const now = Date.now(), H = 3600000, iso = (h) => new Date(now - h * H).toISOString();
  const card = (id, card_kind, summary, human_action, project, h, priority, answer, more) => ({ id, card_kind, summary, human_action, project, priority, answer, assignee: null, remind_at: now - h * H + 24 * H, link: null, state: "open", raised_at: now - h * H, ...more });
  const store = {
    cards: [
      card("c1", "human_judgment", "当たり判定の許容差を 0.5 px にすると、古い端末でも処理が間に合います。", "当たり判定の許容差を 0.5 px にしてよいか決める", "sample-engine", 2, "high", { kind: "text", who: "このカードの持ち主本人だけが答えられます。" }),
      card("c2", "human_judgment", "終わったと見られるタスクが 3 件あります。", null, "sample-tools", 20, "normal", { kind: "options", options: [{ label: "対象を cancelled にする", confirm: "対象のタスクを全部、取り消しにします。" }, { label: "保留する" }] }),
      card("c3", "human_action", "設定の画面を作り直しました。", "設定の画面を実機で開いて確かめる", "sample-game", 50, "low", { kind: "none", why: "終わると、このカードは自動で閉じます。" }, { assignee: "K", link: "https://example.com/build/12" })],
    events: [
      { id: "1", at: now - 30 * H, exact: true, kind: "pr.merged", origin: "github", project: "sample-tools", subject: "sample-tools#38", title: "設定の画面を作り直す", detail: {} },
      { id: "2", at: now - 5 * H, exact: false, kind: "service.stopped", origin: "excubitor", project: null, subject: "sample-build", title: null, detail: {} },
      { id: "3", at: now - 2 * H, exact: true, kind: "card.raised", origin: "cards", project: "sample-engine", subject: "c1", title: "当たり判定の許容差", detail: {} }],
    fronts: [
      { id: "front_a", name: "朝の見回り", kind: "artifact", owner: "sample-user", shared: false, origin: null, redirect: null, grants: ["cards:read", "loops:read"], state: "waiting" },
      { id: "front_b", name: "ビルドの番", kind: "relay", owner: "sample-user", shared: true, origin: "https://build.example.com", redirect: "https://build.example.com/back", grants: ["events:read"], state: "approved" }],
    connections: [{ id: "fc_1", user: "sample-user", name: "ビルドの番", kind: "relay", selfDeclared: false, grants: ["events:read"], connectedAt: iso(3), lastSeenAt: iso(0.01), state: "live" }],
    drafts: [{ id: "fd_1", name: "朝の見回り", user: "sample-user", state: "open", problems: 0, createdAt: iso(1), body: { title: "週末の見回り", definition: { initial: "s1", states: [{ id: "s1" }] } } }],
  };
  const run = (id, provider, project, status, h) => ({ id, provider, host: "sample-site", status, last_seen_at: Math.floor((now - h * H) / 1000), metadata: { project } });
  const runs = { active: [run("r1", "claude", "sample-engine", "active", 0.1), run("r2", "codex", "sample-game", "active", 0.02)], lost: [run("r3", "claude", "sample-tools", "lost", 2)], recent_ended: [run("r4", "codex", "sample-tools", "ended", 6)] };
  const loops = [{ id: "review", title: "PR の審査", lapUnit: "回め", back: "落ちたら、直して同じ PR で審査をやり直します。", steps: ["順番待ち", "審査中", "合格", "マージ"].map((label) => ({ label })), items: [{ key: "p1", label: "sample-engine #41", step: 1, condition: "human", who: "作った側", what: "直して、もう一度審査に出すのを待っています", lap: 3 }, { key: "p2", label: "sample-tools #38", step: 2, condition: "moving", who: "Revisor", what: "マージされるのを待っています", lap: 1 }] }];
  let gap = 0; // これより前の続きは、もう無い
  const read = {
    "cards.list": () => ({ cards: store.cards, discarded_count: 0 }),
    "events.list": ({ after }) => ({ events: store.events.filter((one) => !after || Number(one.id) > Number(after) || Number(after) < gap).sort((a, b) => b.at - a.at), cursor: store.events.at(-1).id, more: false, continued: !(gap && after && Number(after) < gap), sources: [{ origin: "cards", state: "on" }, { origin: "excubitor", state: "on" }, { origin: "hooks", state: "off" }, { origin: "loops", state: own ? "on" : "not_granted" }] }),
    "sessions.list": () => runs, "loops.list": () => ({ loops }),
    "fronts.list": () => ({ me: "sample-user", grants: ["cards:read", "cards:write", "events:read", "loops:read"], fronts: store.fronts, connections: store.connections, drafts: store.drafts }),
  };
  const find = (list, id) => list.find((one) => one.id === id);
  const act = {
    "cards.triage": ({ id, ...more }) => Object.assign(find(store.cards, id), more, more.remind_at ? { remind_at: Date.parse(more.remind_at) } : {}),
    "cards.answer": ({ id, answer }) => { store.cards = store.cards.filter((one) => one.id !== id); store.events.push({ id: String(store.events.length + 1), at: Date.now(), exact: true, kind: "card.closed", origin: "cards", project: null, subject: id, title: answer, detail: {} }); return { ok: true }; },
    "fronts.register": (input) => { store.fronts.push({ id: "front_" + (store.fronts.length + 1), owner: "sample-user", origin: null, redirect: null, ...input, state: "waiting" }); return { ok: true }; },
    "fronts.approve": ({ id }) => Object.assign(find(store.fronts, id), { state: "approved" }), "fronts.stop": ({ id }) => Object.assign(find(store.fronts, id), { state: "stopped" }), "fronts.key": () => ({ key: "見本の鍵 (本物ではない)" }),
    "connections.disconnect": ({ id }) => { store.connections = store.connections.filter((one) => one.id !== id); return { ok: true }; },
    "drafts.adopt": ({ id }) => Object.assign(find(store.drafts, id), { state: "adopted" }), "drafts.decline": ({ id }) => Object.assign(find(store.drafts, id), { state: "declined" }),
  };
  const names = (level) => Object.keys(operations.operations).filter((op) => operations.operations[op].level === level);
  const hello = { reads: names("read").filter((op) => own || op !== "fronts.list"), writes: names("write"), ...(own ? { humans: names("human") } : {}) };
  const calls = [], done = new Map();
  let cut = false;
  const link = ({ onData, onState }) => {
    let reads = [], known = {}, timer = null;
    const wait = () => new Promise((next) => setTimeout(next, 60));
    async function sync() {
      clearTimeout(timer);
      timer = setTimeout(sync, 30000);
      const asked = structuredClone(reads);
      await wait();
      calls.push(asked);
      if (cut) return onState({ state: "waiting", error: "unreachable" });
      for (const one of asked) {
        if (!hello.reads.includes(one.op)) { onData(one.key, null, { error: "operation_not_listed" }); continue; }
        const told = structuredClone(read[one.op](one.input ?? {})), mark = JSON.stringify(told);
        if (known[one.key] !== mark) { known[one.key] = mark; onData(one.key, told); }
      }
      onState({ state: "live", at: Date.now(), hello });
    }
    return {
      want(next) { reads = next; }, sync, start() { onState({ state: "connecting" }); return sync(); }, stop() { clearTimeout(timer); },
      async act(op, input, requestId) {
        await wait();
        if (cut) return { error: "unreachable", requestId };
        if (![...hello.writes, ...(hello.humans ?? [])].includes(op)) return { error: "operation_not_listed", requestId };
        if (!done.has(requestId)) done.set(requestId, structuredClone(act[op](input)) ?? {});
        void sync();
        return { ...done.get(requestId), requestId };
      },
    };
  };
  return { link, calls, done, store, cut: (on) => { cut = on; }, breakOff: () => { const id = Number(store.events.at(-1).id) + 10; gap = id; store.events = [{ id: String(id), at: Date.now(), exact: true, kind: "card.raised", origin: "cards", project: null, subject: "c9", title: null, detail: {} }]; }, add: (event) => store.events.push({ id: String(store.events.length + 1), at: Date.now(), exact: true, project: null, detail: {}, ...event }) };
}
