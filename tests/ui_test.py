"""Tests de la page de reglage (ui/index.html) dans Chrome, avec le pont simule.

Lancer : python3 tests/ui_test.py  (Playwright + Chrome installes)
"""
import pathlib
import sys

from playwright.sync_api import sync_playwright

PAGE = pathlib.Path(__file__).resolve().parent.parent / "ui" / "index.html"
echecs = []


def check(cond, msg):
    if not cond:
        echecs.append(msg)
        print("ECHEC :", msg)


def run(browser, touch):
    ctx = browser.new_context(viewport={"width": 1100, "height": 720}, has_touch=touch, is_mobile=False)
    page = ctx.new_page()
    errors = []
    page.on("console", lambda m: errors.append(m.text) if m.type == "error" else None)
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto(PAGE.as_uri())
    page.wait_for_selector(".neo-key")

    def sent():
        return page.evaluate("window.__sent")

    def glide(x0, y0, x1, y1, steps=10):
        for i in range(1, steps + 1):
            page.mouse.move(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps)

    def center(sel):
        r = page.locator(sel).bounding_box()
        return r["x"] + r["width"] / 2, r["y"] + r["height"] / 2

    def last():
        return sent()[-1]

    def box(sel):
        return page.locator(sel).first.bounding_box()

    mode = "tactile" if touch else "souris"

    # hauteur des boutons (cahier des charges, regle de hauteur)
    h = box(".btn")["height"]
    check(h == (44 if touch else 36), f"{mode} : hauteur de bouton {h}")
    if touch:
        # consommation Claude au toucher : choix direct, puis la fenetre de 7 jours
        page.tap(".neo-key >> nth=7")
        rb = box('[data-act="pick-claude"]')
        check(rb is not None and rb["height"] >= 44, f"tactile : rangee Consommation Claude >= 44 px ({rb})")
        page.tap('[data-act="pick-claude"]')
        check(last() == {"t": "key.set", "page": 0, "key": 7, "action": {"type": "claude", "window": "session"}},
              f"tactile : claude session : {last()}")
        page.wait_for_timeout(50)   # reponse asynchrone du pont simule : le panneau est redessine
        wb = box('[data-win="week"]')
        check(wb is not None and wb["height"] >= 44, f"tactile : bouton Semaine >= 44 px ({wb})")
        page.tap('[data-win="week"]')
        check(last() == {"t": "key.set", "page": 0, "key": 7, "action": {"type": "claude", "window": "week"}},
              f"tactile : claude semaine : {last()}")
        ctx.close()
        return errors

    # onglet par defaut
    check(page.locator('[role=tab][aria-selected=true]').inner_text().strip() == "Touches", "onglet Touches par defaut")

    # touche vide : choix d'une action
    page.click(".neo-key >> nth=7")
    page.click("text=Ouvrir une application")
    check(last() == {"t": "open.browse", "page": 0, "key": 7}, f"open.browse : {last()}")
    # dialogue annule : le champ Cible reste pour saisir une adresse (relecture finale)
    page.fill("#f-target", "steam://rungameid/1")
    page.press("#f-target", "Enter")
    check(last() == {"t": "open.target", "page": 0, "key": 7, "target": "steam://rungameid/1"}, f"open.target : {last()}")
    # une image SVG deposee sur l'apercu est refusee sans rien envoyer
    page.wait_for_selector("#f-icon")
    n = len(sent())
    page.evaluate("""() => {
        const dt = new DataTransfer();
        dt.items.add(new File(['<svg/>'], 'logo.svg', { type: 'image/svg+xml' }));
        const t = document.querySelector('#f-icon');
        t.dispatchEvent(new DragEvent('dragover', { dataTransfer: dt, bubbles: true }));
        t.dispatchEvent(new DragEvent('drop', { dataTransfer: dt, bubbles: true }));
    }""")
    check(len(sent()) == n, f"svg refuse : {sent()[n:]}")
    check(page.locator(".toast.show").count() == 1, "svg refuse : message affiche")
    page.click(".neo-key >> nth=7")
    page.click("text=Vider la touche")

    page.click(".neo-key >> nth=7")
    page.click("button:has-text('Raccourci')")
    page.keyboard.press("Control+Shift+S")
    check(last().get("t") == "key.set" and last().get("action") == {"type": "hotkey", "vk": [17, 16, 83]},
          f"raccourci : {last()}")

    # vider la touche, puis OBS : scene choisie dans la liste, enregistrement direct
    page.click(".neo-key >> nth=7")
    page.click("text=Vider la touche")
    check(last() == {"t": "key.clear", "page": 0, "key": 7}, f"vider : {last()}")
    page.click(".neo-key >> nth=7")
    page.click("button:has-text('OBS')")
    page.click("text=Changer de sc\u00e8ne")
    page.select_option("#f-obsname", "Pause")
    check(last() == {"t": "key.set", "page": 0, "key": 7, "action": {"type": "obs", "op": "scene", "name": "Pause"}},
          f"obs scene : {last()}")
    page.click("text=Enregistrement")
    check(last().get("action") == {"type": "obs", "op": "record"}, f"obs record : {last()}")

    # consommation Claude : rangee sous Dossier, deux fenetres, ni titre ni changement d'icone
    page.wait_for_timeout(50)
    page.click("text=Vider la touche")
    page.click(".neo-key >> nth=7")
    titres = page.locator("#panel .row b").all_inner_texts()
    check(titres[-2:] == ["Dossier", "Consommation Claude"], f"rangee sous Dossier : {titres}")
    page.click('[data-act="pick-claude"]')
    check(last() == {"t": "key.set", "page": 0, "key": 7, "action": {"type": "claude", "window": "session"}},
          f"claude session : {last()}")
    page.wait_for_timeout(50)
    check(page.locator("#panel h2").inner_text().strip() == "Consommation Claude", "titre du panneau")
    ses, sem = page.locator('[data-win="session"]'), page.locator('[data-win="week"]')
    check(ses.inner_text().strip() == "Session \u00b7 5 h" and ses.get_attribute("aria-pressed") == "true",
          f"Session pressee : {ses.inner_text()} {ses.get_attribute('aria-pressed')}")
    check(sem.inner_text().strip() == "Semaine \u00b7 7 j" and sem.get_attribute("aria-pressed") == "false",
          f"Semaine non pressee : {sem.inner_text()} {sem.get_attribute('aria-pressed')}")
    check(page.locator("#f-title").count() == 0 and page.locator("#f-icon").count() == 0, "ni titre ni changement d'icone")
    check(page.locator("#panel .preview").count() == 1, "apercu de la touche garde")
    check(page.locator("text=Mise \u00e0 jour toutes les 2 minutes").count() == 1, "ligne d'explication")
    sb = box('[data-win="week"]')
    hit = page.evaluate(f"(() => {{ const e = document.elementFromPoint({sb['x'] + sb['width'] / 2}, {sb['y'] - 3}); return e && e.closest('[data-win]') ? e.closest('[data-win]').dataset.win : null; }})()")
    check(hit == "week", f"zone de clic de Semaine >= 44 px : {hit}")
    sem.click()
    check(last() == {"t": "key.set", "page": 0, "key": 7, "action": {"type": "claude", "window": "week"}},
          f"claude semaine : {last()}")
    page.wait_for_timeout(50)
    check(page.locator('[data-win="week"]').get_attribute("aria-pressed") == "true", "Semaine pressee apres le clic")
    # remettre la touche 7 comme avant (les tests suivants l'utilisent)
    page.click("text=Vider la touche")
    page.click(".neo-key >> nth=7")
    page.click("button:has-text('OBS')")
    page.click("text=Enregistrement")
    page.wait_for_timeout(50)

    # Infobar
    page.click(".neo-bar")
    check(page.locator('[role=tab][aria-selected=true]').inner_text().strip() == "Infobar", "clic Infobar -> onglet Infobar")
    page.click("text=Horloge")
    check(last() == {"t": "bar.mode", "mode": "clock"}, f"bar.mode : {last()}")

    # eclairage des boutons de page : interrupteur, allume par defaut
    page.wait_for_timeout(60)   # reponse asynchrone du pont simule a bar.mode : le panneau est redessine
    sw = page.locator('#touch-light[role="switch"]')
    check(sw.count() == 1 and sw.is_visible(), "interrupteur d'eclairage visible")
    check(sw.get_attribute("aria-checked") == "true", "eclairage allume par defaut")
    sb = box("#touch-light")
    check(sb is not None and sb["height"] >= 44, f"interrupteur : zone de clic >= 44 px ({sb})")
    sw.click()
    page.wait_for_timeout(60)
    check(last() == {"t": "touch.light", "on": False}, f"touch.light eteint : {last()}")
    check(page.locator("#touch-light").get_attribute("aria-checked") == "false", "interrupteur eteint apres le clic")
    page.locator("#touch-light").focus()
    page.keyboard.press("Space")
    page.wait_for_timeout(60)
    check(last() == {"t": "touch.light", "on": True}, f"touch.light au clavier : {last()}")
    check(page.locator("#touch-light").get_attribute("aria-checked") == "true", "interrupteur rallume au clavier")
    check(page.evaluate("document.activeElement && document.activeElement.id") == "touch-light",
          "le focus reste sur l'interrupteur")

    # disposition : glisser l'heure pres du centre, l'aimant la cale a x = 124 et y = 29
    page.wait_for_selector('.bar-it[data-item="time"]')
    stage = page.locator(".bar-stage").bounding_box()
    s = stage["width"] / 248
    x0, y0 = center('.bar-it[data-item="time"]')
    page.mouse.move(x0, y0)
    page.mouse.down()
    glide(x0, y0, x0 + 110 * s, y0 + 1 * s)
    # un etat qui arrive en plein glisser (le panneau est redessine)
    page.evaluate("window.__recv(Object.assign(window.__mockState(), {obs: {host: '127.0.0.1', port: 4455, hasPassword: false, connected: true}}))")
    glide(x0 + 110 * s, y0 + 1 * s, x0 + 109 * s, y0 + 1 * s, 2)
    page.mouse.up()
    page.wait_for_timeout(100)
    check(last() == {"t": "bar.item", "item": "time", "x": 124, "y": 29, "size": 30, "align": "left", "font": "Segoe UI"},
          f"glisser l'heure : {last()}")
    # police, taille, alignement, clavier
    page.select_option("#bar-font", "Consolas")
    check(last().get("font") == "Consolas" and last().get("item") == "time", f"police : {last()}")
    page.evaluate("""() => { const r = document.querySelector('#bar-size'); r.value = 36;
        r.dispatchEvent(new Event('input', { bubbles: true })); r.dispatchEvent(new Event('change', { bubbles: true })); }""")
    check(last().get("size") == 36, f"taille : {last()}")
    page.click('[data-align="right"]')
    check(last().get("align") == "right", f"alignement : {last()}")
    page.focus('.bar-it[data-item="time"]')
    page.keyboard.press("ArrowRight")
    check(last().get("x") == 125 and last().get("y") == 29, f"fleche droite : {last()}")
    # le focus reste sur le reglage : deux fleches sur la taille donnent deux changements (relecture)
    page.focus("#bar-size")
    page.keyboard.press("ArrowRight")
    page.keyboard.press("ArrowRight")
    check(last().get("size") == 38 and last().get("item") == "time", f"taille au clavier : {last()}")
    # choisir l'element au clavier : le focus le choisit, les fleches et les reglages le suivent
    page.focus('.bar-it[data-item="date"]')
    check(page.locator("text=\u00c9l\u00e9ment \u00b7 Date").count() == 1, "le focus choisit la date")
    page.keyboard.press("ArrowLeft")
    check(last().get("item") == "date" and last().get("x") == 231, f"fleche sur la date : {last()}")
    # zone de clic d'au moins 44 px autour d'un petit element
    dx, dy = center('.bar-it[data-item="date"]')
    hit = page.evaluate(f"(() => {{ const e = document.elementFromPoint({dx}, {dy - 20}); return e && e.closest('.bar-it') ? e.closest('.bar-it').dataset.item : null; }})()")
    check(hit == "date", f"zone de clic de la date : {hit}")
    # mode Page : les points n'ont pas de police
    page.click('[data-bar="page"]')
    page.click('.bar-it[data-item="dots"]')
    check(page.locator("#bar-font").count() == 0, "pas de police pour les points")
    page.click('[data-bar="clock"]')

    # touche remplie : actions destructives visibles sans survol
    page.click(".neo-key >> nth=0")
    check(page.locator("text=Vider la touche").is_visible(), "Vider la touche visible")

    # echange par glisser-deposer
    a = box(".neo-key >> nth=0")
    b = box(".neo-key >> nth=5")
    page.mouse.move(a["x"] + a["width"] / 2, a["y"] + a["height"] / 2)
    page.mouse.down()
    for i in range(1, 11):
        page.mouse.move(a["x"] + a["width"] / 2 + (b["x"] - a["x"]) * i / 10,
                        a["y"] + a["height"] / 2 + (b["y"] - a["y"]) * i / 10)
    page.mouse.up()
    page.wait_for_timeout(400)
    check(last() == {"t": "key.swap", "from": [0, 0], "to": [0, 5]}, f"key.swap : {last()}")

    # glisser une touche sur une autre page : survoler la pastille ouvre la page, puis deposer
    x0, y0 = center(".neo-key >> nth=1")
    px, py = center('.page-ind [data-page="1"]')
    page.mouse.move(x0, y0)
    page.mouse.down()
    glide(x0, y0, px, py)
    check(page.locator(".floating").count() == 1, "la touche se souleve et suit le pointeur")
    page.wait_for_timeout(700)
    check(last() == {"t": "page.select", "page": 1}, f"survol de la pastille : {last()}")
    page.evaluate("window.__recv(window.__mockState())")      # un etat qui arrive en plein glisser
    kx, ky = center(".neo-key >> nth=3")
    glide(px, py, kx, ky)
    page.mouse.up()
    page.wait_for_timeout(400)
    check(last() == {"t": "key.swap", "from": [0, 1], "to": [1, 3]}, f"key.swap entre pages : {last()}")
    check(page.locator(".floating").count() == 0, "la vignette se cale puis disparait")
    page.click('.page-ind [data-page="0"]')
    page.wait_for_timeout(100)
    # deux glisser enchaines : le second commence pendant que le premier se cale (relecture)
    n0 = len(sent())
    ax, ay = center(".neo-key >> nth=2")
    bx, by = center(".neo-key >> nth=6")
    page.mouse.move(ax, ay)
    page.mouse.down()
    glide(ax, ay, bx, by, 5)
    page.mouse.up()
    cx, cy = center(".neo-key >> nth=3")
    dx2, dy2 = center(".neo-key >> nth=7")
    page.mouse.move(cx, cy)
    page.mouse.down()
    glide(cx, cy, dx2, dy2, 5)
    page.mouse.up()
    page.wait_for_timeout(500)
    swaps = [m for m in sent()[n0:] if m.get("t") == "key.swap"]
    check(swaps == [{"t": "key.swap", "from": [0, 2], "to": [0, 6]}, {"t": "key.swap", "from": [0, 3], "to": [0, 7]}],
          f"deux glisser enchaines : {swaps}")
    page.click('.page-ind [data-page="0"]')

    # la touche visee s'ecarte vers la place liberee sans cesser d'etre la cible (relecture : clignotement)
    page.wait_for_timeout(50)   # reponse asynchrone du pont simule au changement de page
    page.evaluate("() => { const s = window.__mockState(); const k = s.pages[0].keys;"
                  " k[6] = k[0]; k[7] = null; window.__recv(s); }")
    k6, k7 = box('.neo-key[data-k="6"]'), box('.neo-key[data-k="7"]')
    y = k6["y"] + k6["height"] / 2
    page.mouse.move(k6["x"] + k6["width"] / 2, y)
    page.mouse.down()
    glide(k6["x"] + k6["width"] / 2, y, k7["x"] + 2, y)
    ecartee = "(document.querySelector('#main .neo-key.aside') || {dataset: {}}).dataset.k || '-'"
    vises, x = [], k7["x"] + 2
    while x < k7["x"] + k7["width"] - 2:
        page.mouse.move(x, y)
        page.wait_for_timeout(30)
        vises.append(page.evaluate(ecartee))
        x += 3
    check(set(vises) == {"7"}, f"cible stable sur toute la touche visee : {vises}")
    page.wait_for_timeout(300)
    r7 = box('.neo-key[data-k="7"]')
    check(abs(r7["x"] - k6["x"]) < 1 and abs(r7["y"] - k6["y"]) < 1,
          f"la touche visee va jusque dans la place liberee : {r7['x']},{r7['y']} contre {k6['x']},{k6['y']}")
    check(page.locator("#main .neo-key.drop").count() == 0, "pas d'anneau sur la touche ecartee")
    page.mouse.move(k6["x"] + k6["width"] / 2, y)
    page.wait_for_timeout(30)
    check(page.evaluate(ecartee) == "-", "revenir sur sa propre place annule l'ecart")
    page.mouse.move(k7["x"] + k7["width"] / 2, y)
    page.wait_for_timeout(250)
    page.mouse.up()
    fl = page.evaluate("(() => { const f = document.querySelector('.floating'); return f && [parseFloat(f.style.left), parseFloat(f.style.top)]; })()")
    check(fl is not None and abs(fl[0] - k7["x"]) < 1 and abs(fl[1] - k7["y"]) < 1,
          f"la vignette se cale sur la place de la touche visee : {fl} contre {k7['x']}, {k7['y']}")
    page.wait_for_timeout(400)
    check(last() == {"t": "key.swap", "from": [0, 6], "to": [0, 7]}, f"depot sur la touche visee : {last()}")

    # glisser l'action d'un plug-in sur une touche
    page.click("[role=tab] >> text=Plug-ins")
    tile = '[data-plugin][data-action="dicter"] .pl-key'
    tb = box(tile)
    check(tb is not None and tb["width"] >= 56 and abs(tb["width"] - tb["height"]) < 1,
          f"vignette de l'action en forme de touche : {tb}")
    check(page.eval_on_selector(tile, "e => getComputedStyle(e).boxShadow.split('rgba').length > 2"),
          "vignette en relief (ombre portee)")
    check(page.locator('[data-plugin][data-action="dicter"] .grip').count() == 1, "poignee de glisser visible")
    x0, y0 = center(tile)
    kx, ky = center(".neo-key >> nth=0")
    page.mouse.move(x0, y0)
    page.mouse.down()
    glide(x0, y0, kx, ky)
    check(page.locator(".floating").count() == 1, "l'action du plug-in suit le pointeur")
    page.mouse.up()
    page.wait_for_timeout(400)
    check(last() == {"t": "key.set", "page": 0, "key": 0,
                     "action": {"type": "plugin", "plugin": "ninjathune.dictee-claude", "action": "dicter"}},
          f"plug-in depose : {last()}")
    page.click("[role=tab] >> text=Touches")

    # au doigt : vrais evenements tactiles (relecture)
    if touch:
        cdp = ctx.new_cdp_session(page)

        def finger(x0, y0, x1, y1, pause=None):
            cdp.send("Input.dispatchTouchEvent", {"type": "touchStart", "touchPoints": [{"x": x0, "y": y0}]})
            for i in range(1, 11):
                cdp.send("Input.dispatchTouchEvent", {"type": "touchMove", "touchPoints": [
                    {"x": x0 + (x1 - x0) * i / 10, "y": y0 + (y1 - y0) * i / 10}]})
                if pause and i == 10:
                    page.wait_for_timeout(pause)
            cdp.send("Input.dispatchTouchEvent", {"type": "touchEnd", "touchPoints": []})
            page.wait_for_timeout(400)

        ax, ay = center(".neo-key >> nth=1")
        bx, by = center(".neo-key >> nth=4")
        finger(ax, ay, bx, by)
        check(last() == {"t": "key.swap", "from": [0, 1], "to": [0, 4]}, f"echange au doigt : {last()}")
        page.click(".neo-bar")
        page.click('[data-bar="clock"]')
        x0, y0 = center('.bar-it[data-item="date"]')
        s = page.locator(".bar-stage").bounding_box()["width"] / 248
        finger(x0, y0, x0 - 108 * s, y0)
        check(last().get("t") == "bar.item" and last().get("item") == "date" and last().get("x") == 124,
              f"Infobar au doigt : {last()}")
        page.click("[role=tab] >> text=Touches")

    # pages : 3 + 7 = 10, le + disparait
    for _ in range(7):
        page.click('[aria-label="Ajouter une page"]')
        page.wait_for_timeout(30)
    check(page.locator('[aria-label="Ajouter une page"]').count() == 0, "le + disparait a 10 pages")
    check(page.locator(".page-ind [aria-current=page]").count() == 1, "une seule page courante")

    # supprimer la page : action discrete (gris), pas en rouge, a la meme place
    pd = page.locator("#page-del")
    check(pd.get_attribute("data-variant") == "discret", "Supprimer la page en action discrete")
    check(pd.evaluate("e => getComputedStyle(e).color") == page.evaluate(
        "(() => { const s = document.createElement('span'); s.style.color = 'var(--text-2)'; document.body.append(s);"
        " const c = getComputedStyle(s).color; s.remove(); return c; })()"), "Supprimer la page en gris, pas en rouge")

    # supprimer une page qui contient des touches demande confirmation
    page.click(".page-ind button >> text=1")
    page.click("text=Supprimer la page")
    check(page.locator("dialog[open]").count() == 1, "confirmation avant suppression")
    page.click("dialog[open] >> text=Annuler")

    # plug-ins
    page.click("[role=tab] >> text=Plug-ins")
    check(page.locator("text=Désinstaller").first.is_visible(), "Desinstaller visible")
    un = page.locator("[data-uninstall]").first
    check(un.get_attribute("data-variant") == "discret", "Desinstaller en action discrete")
    check(un.evaluate("e => getComputedStyle(e).color") == page.evaluate(
        "(() => { const s = document.createElement('span'); s.style.color = 'var(--text-2)'; document.body.append(s);"
        " const c = getComputedStyle(s).color; s.remove(); return c; })()"), "Desinstaller en gris, pas en rouge")

    # mise a jour : bouton dans l'en-tete, sans deplacer Configuration
    check(page.locator("#update-btn").count() == 0, "pas de bouton sans mise a jour")
    cfg_x = page.locator("#menu-btn").bounding_box()["x"]
    page.evaluate("window.__recv(Object.assign(window.__mockState(), {update: '1.0.23'}))")
    page.wait_for_selector("#update-btn")
    check(page.locator("#update-btn").get_attribute("aria-label") == "Mettre \u00e0 jour vers v1.0.23", "libelle du bouton")
    check(abs(page.locator("#menu-btn").bounding_box()["x"] - cfg_x) < 0.5, "Configuration reste en place")
    page.click("#update-btn")
    check(last() == {"t": "update.install"}, f"mise a jour : {last()}")
    page.wait_for_timeout(50)   # la reponse du pont simule passe avant l'etat injecte
    page.evaluate("window.__recv(Object.assign(window.__mockState(), {update: '1.0.23', updating: true}))")
    check(page.locator('#update-btn[aria-busy="true"]').count() == 1, "bouton occupe")
    w0 = page.locator("#update-btn").bounding_box()["width"]
    n = len(sent())
    page.click("#update-btn")
    check(len(sent()) == n, "clic ignore pendant l'installation")
    check(abs(page.locator("#update-btn").bounding_box()["width"] - w0) < 0.5, "largeur constante")
    page.evaluate("window.__recv(window.__mockState())")
    page.click("#menu-btn")
    check(page.locator("#menu >> text=Version 1.0.22").count() == 1, "version dans le menu Configuration")
    page.click("#menu-btn")

    # Neo absent
    page.evaluate("window.__recv(Object.assign({}, window.__mockState(), {connected:false}))")
    check(page.locator("text=Neo absent").is_visible(), "Neo absent affiche")

    ctx.close()
    return errors


with sync_playwright() as p:
    browser = p.chromium.launch(channel="chrome", headless=True)
    errs = run(browser, False) + run(browser, True)
    browser.close()

check(errs == [], f"erreurs console : {errs}")
print("ui_test :", "ECHEC" if echecs else "OK")
sys.exit(1 if echecs else 0)
