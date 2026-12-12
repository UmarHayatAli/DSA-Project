/* Built-in demo data. Used ONLY when the C++ API cannot be reached
   (file:// or server offline). Mirrors the JSON shapes of the real API. */
window.CASELAW_DEMO = (function () {
  "use strict";

  var stats = { cases: 54359, words: 221742, firstYear: 1837, lastYear: 2009, barrels: 20 };

  // Real top-10 results for "negligence" (6,635 cases). Snippets are plain text;
  // the demo search wraps query words in <mark> the way the server does.
  var cases = [
    { docID: 6953, title: "James v. Orrell", citation: "68 Ark. 284", date: "1900-06-16", court: "Supreme", score: 9.25, pagerank: 0.9507,
      snippet: "... the burden is upon the defendant to show that such loss was not caused by the negligence of him or his servants; and, unless you find that the loss was not caused by such negligence ..." },
    { docID: 7571, title: "Hot Springs Street Railroad v. Hildreth", citation: "72 Ark. 572", date: "1904-07-02", court: "Supreme", score: 9.13, pagerank: 0.8812,
      snippet: "... a passenger who alights from a moving car is not, as matter of law, guilty of contributory negligence; the question of negligence was properly left to the jury ..." },
    { docID: 19017, title: "Coca Cola Bottling Co. v. Shipp", citation: "174 Ark. 130", date: "1927-05-23", court: "Supreme", score: 9.08, pagerank: 0.9644,
      snippet: "... a bottler who sells beverages for human consumption is liable for negligence in permitting foreign substances to enter the bottle, though there be no privity of contract ..." },
    { docID: 8991, title: "St. Louis & San Francisco Railroad v. Ferrell", citation: "84 Ark. 270", date: "1907-11-04", court: "Supreme", score: 9.06, pagerank: 0.7420,
      snippet: "... the negligence of the engineer in failing to keep a lookout was the proximate cause of the injury, and the company is answerable for the negligence of its servants ..." },
    { docID: 30306, title: "Chism v. Phelps", citation: "228 Ark. 936", date: "1958-03-24", court: "Supreme", score: 9.06, pagerank: 0.8135,
      snippet: "... comparative negligence statute requires the jury to weigh the negligence of each party; where the negligence of the plaintiff is less than that of the defendant ..." },
    { docID: 3789, title: "Hot Springs Railroad v. Newman", citation: "36 Ark. 607", date: "1880-11-00", court: "Supreme", score: 9.03, pagerank: 0.6971,
      snippet: "... gross negligence is the want of slight care and diligence; the instruction that the company was bound only against gross negligence was erroneous ..." },
    { docID: 16179, title: "Wisconsin & Arkansas Lumber Co. v. Scott", citation: "153 Ark. 65", date: "1922-04-03", court: "Supreme", score: 9.03, pagerank: 0.7788,
      snippet: "... the master owes the servant the duty to exercise ordinary care to furnish a reasonably safe place to work, and negligence in this respect is not a risk assumed ..." },
    { docID: 10810, title: "Helena Hardwood Lumber Co. v. Maynard", citation: "99 Ark. 377", date: "1911-05-29", court: "Supreme", score: 9.01, pagerank: 0.7203,
      snippet: "... an infant employee is not chargeable with the same degree of care as an adult, and whether he was guilty of negligence was a question for the jury ..." },
    { docID: 11109, title: "Minor v. Mapes", citation: "102 Ark. 351", date: "1912-02-19", court: "Supreme", score: 9.01, pagerank: 0.8026,
      snippet: "... the gist of the action is negligence, and an allegation that the defendant failed to use ordinary care in the management of the automobile states a cause of action ..." },
    { docID: 4330, title: "Citizens' Street Railway v. Steen", citation: "42 Ark. 321", date: "1883-11-00", court: "Supreme", score: 9.00, pagerank: 0.6644,
      snippet: "... a child of tender years cannot be charged with contributory negligence, nor is the negligence of the parent to be imputed to the child ..." }
  ];

  var headMatter =
    "James v. Orrell.\n" +
    "Opinion delivered June 16, 1900.\n" +
    "Bailment — Negligence — Burden of Proof. — In an action against a cotton ginner to recover damages for cotton lost while in his possession, it was error to instruct the jury that, “the loss of the cotton being admitted, the burden is upon the defendant to show that such loss was not caused by the negligence of him or his servants.” (Page 287.)\n" +
    "Appeal from Conway Circuit Court.\n" +
    "Jeremiah G. Wallace, Judge.";

  var opinion =
    "(after stating the facts.) The defendant offered to prove on the trial that the cotton was being withheld by him from being ginned at the instance and request of Gray, one of the appellees, at the time it was stolen, and at the time of the burning of the gin; and this was not allowed by the court, to which he excepted, and made this the first ground of his motion for a new trial. ...\n\n" +
    "There was prejudicial error in the court’s instruction to the jury as to the burden of proof. It told the jury that, “the loss of the cotton being admitted, the burden is upon the defendant to show that such loss was not caused by the negligence of him or his servants; and, unless you find by a preponderance of the evidence that the loss was not caused by such negligence, your verdict will be for the plaintiff.” This is error, for which the judgment must be reversed.\n\n" +
    "The ginner who receives cotton to be ginned for hire is a bailee for the mutual benefit of himself and the owner, and is bound to exercise ordinary care for its safe keeping; that is, such care as a man of ordinary prudence would take of his own property under like circumstances. He is not an insurer, and he is answerable only for a loss which results from his want of ordinary care. When the bailor has shown the delivery of the property and the failure of the bailee to return it upon demand, he has made a prima facie case; but when the bailee answers that the property was destroyed by fire, or taken by theft, and shows the manner of its loss, the burden is upon the bailor to show that the fire or the theft was occasioned by the negligence of the bailee.\n\n" +
    "Such is the rule declared by the weight of authority, and we think it is founded in reason. The law does not presume negligence from the mere fact of a loss by fire or by theft, for these are casualties which may befall the most careful of men. To require the bailee to prove a negative, and to show affirmatively that he and his servants were free from fault, is to make him in effect an insurer of the goods, which his contract does not undertake.\n\n" +
    "The evidence offered by the defendant, that the cotton was held back from the gin at the request of one of the owners, was competent upon the question whether the defendant had exercised ordinary care, and it should have been admitted. For the errors indicated, the judgment is reversed, and the cause remanded for a new trial.";

  var suggestWords = [
    { word: "negligence", df: 6635 }, { word: "negligent", df: 5012 }, { word: "negligently", df: 2210 },
    { word: "neglect", df: 3980 }, { word: "contract", df: 15200 }, { word: "contracts", df: 6100 },
    { word: "contractor", df: 2400 }, { word: "habeas", df: 1300 }, { word: "adverse", df: 7800 },
    { word: "appellant", df: 41000 }, { word: "appellee", df: 39000 }, { word: "affirmed", df: 45000 }
  ];

  function tokenize(q) {
    return (String(q).toLowerCase().match(/[a-z0-9]+/g) || []).filter(function (w, i, a) { return a.indexOf(w) === i; });
  }
  function esc(s) {
    return String(s).replace(/[&<>"']/g, function (c) { return { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]; });
  }
  function markWords(text, words) {
    if (!words.length) return text;
    var re = new RegExp("\\b(" + words.map(function (w) { return w.replace(/[^a-z0-9]/g, ""); }).join("|") + ")\\b", "gi");
    return text.replace(re, "<mark>$1</mark>");
  }
  // A word with no vowel ("xkcd", "zzz") is treated as unknown so the empty state can be seen.
  function isUnknown(w) { return !/[aeiouy0-9]/.test(w); }

  function search(q, page, size) {
    var words = tokenize(q);
    var unknown = words.filter(isUnknown);
    page = Math.max(1, page || 1); size = size || 10;
    if (!words.length || unknown.length) {
      return { query: q, words: words, unknown: unknown, total: 0, page: page, size: size, ms: 0.4, results: [] };
    }
    var isNeg = words.length === 1 && words[0] === "negligence";
    var total = isNeg ? 6635 : 3351;
    var ms = isNeg ? 3.1 : 46.3;
    var results = cases.map(function (c, i) {
      return {
        docID: c.docID, title: c.title, citation: c.citation, date: c.date, court: c.court,
        score: page === 1 ? c.score : +(c.score * Math.pow(0.985, (page - 1) * 10 + i) - 0.4).toFixed(2),
        snippet: markWords(esc(c.snippet), words)
      };
    });
    return { query: q, words: words, unknown: [], total: total, page: page, size: size, ms: ms, results: results };
  }

  function suggest(prefix) {
    var p = String(prefix || "").toLowerCase();
    var list = !p ? [] : suggestWords.filter(function (s) { return s.word.indexOf(p) === 0 && s.word !== p; })
      .sort(function (a, b) { return b.df - a.df; }).slice(0, 8);
    return { prefix: p, suggestions: list };
  }

  function getCase(docID) {
    var id = parseInt(docID, 10);
    var c = null;
    for (var i = 0; i < cases.length; i++) if (cases[i].docID === id) c = cases[i];
    if (!c) c = { docID: id, title: cases[0].title, citation: cases[0].citation, date: cases[0].date, court: "Supreme", pagerank: 0.9507 };
    var M = ["January","February","March","April","May","June","July","August","September","October","November","December"];
    var d = /^(\d{4})-(\d{2})-(\d{2})$/.exec(c.date) || [];
    var delivered = +d[3] ? M[+d[2] - 1] + " " + (+d[3]) + ", " + d[1] : (+d[2] ? M[+d[2] - 1] + " Term, " + d[1] : d[1]);
    var hm = c.docID === 6953 ? headMatter
      : headMatter.replace(/^James v\. Orrell\./, c.title + ".").replace("June 16, 1900", delivered);
    return {
      docID: c.docID, title: c.title, name: c.title, citation: c.citation, date: c.date, court: c.court,
      pagerank: c.pagerank, wordCount: (opinion.match(/\S+/g) || []).length,
      headMatter: hm,
      opinions: [{ type: "majority", author: "Hughes, J.", text: opinion }]
    };
  }

  return { stats: stats, search: search, suggest: suggest, getCase: getCase };
})();
