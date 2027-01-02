// Domain: declarative-screen
"use strict";
const asked = new URLSearchParams(location.search), own = asked.get("own") !== "0", mine = asked.get("app") === "my-morning";
const SCENES = ["cards", "card", "events", "sessions", "loops", "fronts"];
const PARTS = ["card-count", "card-list", "card-detail", "card-answer", "card-triage", "event-log", "event-sources", "session-list", "loop-board", "front-connections", "front-list", "front-register", "front-drafts"];
const files = [mine ? "my-morning.app" : "control.app", ...SCENES.map((name) => name + ".scene"), ...PARTS.map((name) => name + ".part"), ...(mine ? ["today.scene", "urgent-cards.part", "my-card-link.part", "lap-dots.part"] : [])];
const read = (name) => fetch(`monad/${name}.json`).then((answer) => answer.json());
// 宣言で書けない見せ方だけを、ページの側で描く。値を受けて、HTML の要素を返す。通信はしない
const draws = {
  "lap-dots": ({ loops }, { el }) => el("ul", { class: "lap-dots" }, (loops || []).flatMap((loop) => loop.items.map((item) => el("li", {}, el("b", {}, "●".repeat(item.lap)), ` ${item.label} (${item.lap} ${loop.lapUnit})`)))),
};
Promise.all([read("interface/concordia.operations"), ...files.map((name) => read("screens/" + name))]).then(([operations, ...declarations]) => {
  window.service = sampleService({ own, operations });
  window.view = openUi({ root: document.getElementById("root"), declarations, link: window.service.link, own, home: "https://cc.example.com", draws, operations });
});
