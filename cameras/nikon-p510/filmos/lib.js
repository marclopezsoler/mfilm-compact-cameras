// the functions web.c asks of its page: Module.page has them
mergeInto(LibraryManager.library, {
  web_sleep__async: true,
  web_sleep: (ms) => Asyncify.handleSleep((wake) => setTimeout(wake, ms)),
  web_now: () => Math.round(performance.now()) | 0,
  web_present: (y0, y1) => Module.page.present(y0, y1),
  web_palette: () => Module.page.palette(),
  web_mode: (ui) => Module.page.mode(ui),
  web_log: (s) => Module.page.log(UTF8ToString(s)),
  web_event: (what, a, b) => Module.page.event(what, a, b),
  web_clock__deps: ['$stringToUTF8'],
  web_clock: (buf, size, date) => {
    const d = new Date(), z = (n) => String(n).padStart(2, '0'), t = z(d.getHours()) + ':' + z(d.getMinutes());
    stringToUTF8(date ? d.getFullYear() + '-' + z(d.getMonth() + 1) + '-' + z(d.getDate()) + ' ' + t : t, buf, size);
  },
});
