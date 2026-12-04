// The browser side of src/frontend/web.c, linked into the web build with
// --js-library.

addToLibrary({
  // Hands text and a pack name to the game, which frees both. text may be
  // null when the browser refused to give it.
  $sokobaniDeliver__deps: ["$stringToNewUTF8"],
  $sokobaniDeliver: (text, name) => {
    _web_deliver(
      text === null ? 0 : stringToNewUTF8(text),
      stringToNewUTF8(name),
    );
  },

  // Saves the data folder to IndexedDB.
  $sokobaniPersist__deps: ["$FS"],
  $sokobaniPersist: () => {
    FS.syncfs(false, (err) => {
      if (err) {
        console.warn("sokobani: could not save to browser storage", err);
      }
    });
  },

  web_init__deps: ["$FS", "$IDBFS", "$sokobaniDeliver"],
  web_init: () => {
    // The data folder lives in IndexedDB, so progress, settings and
    // imported level files survive a reload. Loading it is asynchronous;
    // the game starts once it is done, or without it if it fails.
    try {
      FS.mkdirTree("/sokobani");
      FS.mount(IDBFS, {}, "/sokobani");
      FS.syncfs(true, (err) => {
        if (err) {
          console.warn("sokobani: could not load browser storage", err);
        }
        _web_storage_ready();
      });
    } catch (err) {
      console.warn("sokobani: browser storage is unavailable", err);
      _web_storage_ready();
    }

    // Ctrl+V reaches the page as a paste event, the only way a page can
    // read the clipboard without asking for permission.
    document.addEventListener("paste", (event) => {
      const text = event.clipboardData
        ? event.clipboardData.getData("text")
        : "";
      if (text) {
        event.preventDefault();
        sokobaniDeliver(text, "Clipboard");
      }
    });
  },

  web_view_width: () => window.innerWidth,
  web_view_height: () => window.innerHeight,

  web_show_canvas: (width, height) => {
    const style = Module.canvas.style;
    style.width = width + "px";
    style.height = height + "px";
  },

  web_persist__deps: ["$sokobaniPersist"],
  web_persist: () => sokobaniPersist(),

  web_request_paste__deps: ["$sokobaniDeliver"],
  web_request_paste: () => {
    if (!navigator.clipboard || !navigator.clipboard.readText) {
      sokobaniDeliver(null, "Clipboard");
      return;
    }

    navigator.clipboard.readText().then(
      (text) => sokobaniDeliver(text, "Clipboard"),
      () => sokobaniDeliver(null, "Clipboard"),
    );
  },

  web_choose_file__deps: ["$FS", "$sokobaniDeliver", "$sokobaniPersist"],
  web_choose_file: () => {
    const input = document.createElement("input");
    input.type = "file";
    input.accept = ".xsb,.sok,.txt";
    input.onchange = async () => {
      const file = input.files && input.files[0];
      if (!file) {
        return;
      }

      const text = await file.text();
      // Kept in the user levels folder, so Custom levels lists it next time.
      try {
        FS.mkdirTree("/sokobani/levels");
        FS.writeFile(
          "/sokobani/levels/" + file.name.replace(/[\/\\]/g, "_"),
          text,
        );
        sokobaniPersist();
      } catch (err) {
        console.warn("sokobani: could not keep " + file.name, err);
      }

      sokobaniDeliver(text, file.name.replace(/\.[^.]*$/, ""));
    };
    input.click();
  },
});
