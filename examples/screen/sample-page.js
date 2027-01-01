// Domain: declarative-screen
"use strict";
const asked = new URLSearchParams(location.search), own = asked.get("own") !== "0";
const service = sampleService({ own });
// 宣言で書けない見せ方だけを、画面の側の部品にする。値を受けて、要素を返す。通信はしない
const parts = {
  "lap-dots": ({ loops }, { el }) => el("ul", { class: "lap-dots" }, (loops || []).flatMap((loop) => loop.items.map((item) => el("li", {}, el("b", {}, "●".repeat(item.lap)), ` ${item.label} (${item.lap} ${loop.lapUnit})`)))),
};
const name = { "cc-control": "cc-control", "my-morning": "my-morning" }[asked.get("doc")] || "cc-control";
fetch(name + ".screen.json").then((answer) => answer.json()).then((doc) => {
  window.view = openScreens({ root: document.getElementById("root"), doc, link: service.link, own, home: "https://cc.example.com", parts, operations: SAMPLE_OPERATIONS });
});
