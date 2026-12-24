#pragma once

// A script for the HUD of the game. It gives the panels the look of the menu: dark tiles, thin grey lines, monospace.
// Only backgrounds, borders and fonts are changed. The game shows low health, low ammo and teams with colors, those stay.
// It can run again at any time: panels that already have the look are left alone, new ones get it.
constexpr const char* hudThemeScript = R"JS((function(on) { try {
    var root = $.GetContextPanel();
    while (root.GetParent()) root = root.GetParent();

    var bg = '#141414d9', line = '1px solid #ffffff33', red = '1px solid #de7f89', none = '#00000000';
    var mono = 'Noto Mono'; // the game can only use the fonts it brings along

    // names the game knows for clearing a style
    var base = { fontFamily: 'font', fontSize: 'font', borderWidth: 'border', borderColor: 'border' };
    function clearStyle(p, key) { p.ClearPropertyFromCode(base[key] || key.replace(/[A-Z]/g, function(c) { return '-' + c.toLowerCase(); })); }

    // p: panel, look: name of the look, style: what to set. The name is kept on the panel.
    function set(p, look, style) {
        if (!p || !p.IsValid()) return;
        var now = p.GetAttributeString('nori-look', '');
        if (!on) look = '';
        if (now === look) return;
        for (var key in style) { if (on) p.style[key] = style[key]; else clearStyle(p, key); }
        p.SetAttributeString('nori-look', look);
    }
    function id(parent, name) { return parent ? parent.FindChildTraverse(name) : null; }
    function each(parent, name, f) { if (parent) parent.FindChildrenWithClassTraverse(name).forEach(f); }
    function box(p, extra) { var s = { backgroundColor: bg, border: line, borderRadius: '3px' }; for (var k in extra) s[k] = extra[k]; set(p, 'box', s); }
    // A tile behind the panel. The background of the game is not used for it, its opacity belongs to cl_hud_background_alpha.
    function tile(p, style) {
        var parent = p ? p.GetParent() : null;
        if (!parent) return;
        var t = parent.FindChild('nori-tile');
        if (!on) { if (t) t.DeleteAsync(0); return; }
        if (t) return;
        t = $.CreatePanel('Panel', parent, 'nori-tile');
        parent.MoveChildBefore(t, p);
        t.hittest = false;
        t.style.width = '100%'; t.style.height = '100%';
        t.style.backgroundColor = bg; t.style.border = line; t.style.borderRadius = '3px';
        for (var key in style) t.style[key] = style[key];
    }
    function clear(p) { set(p, 'clear', { backgroundColor: none }); }
    function font(p, extra) { var s = { fontFamily: mono }; for (var k in extra) s[k] = extra[k]; set(p, 'font', s); }

    // health and armor
    var ha = id(root, 'HudHealthArmor');
    if (ha) {
        tile(id(ha, 'HudHealthArmorBG'));
        var haTile = ha.FindChild('nori-tile');
        if (on && haTile) haTile.style.border = ha.BHasClass('hud-HA--critical') ? red : line;
        clear(id(ha, 'HudHealthBG')); clear(id(ha, 'HudArmorBG'));
        set(ha, 'corner', { margin: '0px 0px 10px 10px' });
        each(ha, 'hud-HA-health-label', function(p) { font(p, { fontSize: '34px', marginTop: '6px' }); });
        each(ha, 'hud-HA-armor-label', function(p) { font(p, { fontSize: '34px', marginTop: '6px' }); });
        ['HealthBar', 'ArmorBar'].forEach(function(n) { set(id(ha, n), 'bar', { border: '0px solid #00000000', boxShadow: 'none', height: '4px', backgroundColor: '#ffffff1f' }); });
    }

    // ammo
    var weapon = id(root, 'HudWeaponPanel');
    if (weapon) {
        tile(id(weapon, 'WeaponPanelBottomBG'));
        clear(id(weapon, 'WeaponPanelBottomBG'));
        set(weapon, 'corner', { margin: '0px 10px 10px 0px' });
        font(id(weapon, 'AmmoTextClip'), { fontSize: '36px' });
        font(id(weapon, 'AmmoTextTotal'), { fontSize: '20px' });
        font(id(weapon, 'KillCount'));
        each(weapon, 'Kills__KillEaterText', function(p) { font(p, { fontSize: '13px' }); });
    }
    each(id(root, 'HudWeaponSelection'), 'weapon-selection-item-name-text', function(p) { font(p, { fontSize: '15px' }); });
    each(id(root, 'HudWeaponSelection'), 'weapon-row-number', function(p) { font(p, { fontSize: '13px' }); });

    // money
    var money = id(root, 'HudMoney');
    if (money) {
        tile(id(money, 'MoneyBG'), { height: '40px', verticalAlign: 'middle', marginLeft: '12px' });
        clear(id(money, 'MoneyBG'));
        each(money, 'money-text-label', function(p) { font(p, { fontSize: '26px' }); });
        ['Money-Add', 'Money-AddFlash', 'Money-Remove'].forEach(function(n) { font(id(money, n), { fontSize: '24px' }); });
    }

    // time, score and players alive
    var teams = id(root, 'HudTeamCounter');
    if (teams) {
        box(id(teams, 'Timer'));
        font(id(teams, 'TimerText'), { fontSize: '20px' });
        each(teams, 'GameScore__BGL', function(p) { box(p); });
        each(teams, 'GameScore__BGR', function(p) { box(p); });
        ['ScoreCT', 'ScoreT'].forEach(function(n) { font(id(teams, n), { fontSize: '20px' }); });
        ['CT', 'T'].forEach(function(t) {
            set(id(teams, 'AliveBackground' + t), 'box', { backgroundImage: 'none', backgroundColor: bg, border: line, borderRadius: '3px' });
            font(id(teams, 'AliveCount' + t), { fontSize: '30px' });
            font(id(teams, 'AliveText' + t), { fontSize: '10px' });
        });
    }

    // radar
    var radar = id(root, 'HudRadar');
    if (radar) {
        each(radar, 'Radar__Round--BorderClass', function(p) { set(p, 'line', { borderWidth: '1px', borderColor: '#ffffff55' }); });
        set(id(radar, 'Radar__Round--Overlay'), 'line', { border: '1px solid #ffffff55' });
        set(id(radar, 'Radar__Square--Border'), 'line', { borderWidth: '1px', borderColor: '#ffffff55' });
        font(id(radar, 'DashboardLabel'), { fontSize: '18px' });
    }

    // kill feed: the game uses the same rows again, so look at every row each time
    each(id(root, 'HudDeathNotice'), 'DeathNotice', function(row) {
        var victim = row.BHasClass('DeathNotice_Victim'), mine = victim || row.BHasClass('DeathNotice_Killer');
        each(row, 'DeathNoticeBGBorder', function(p) { set(p, mine ? 'mine' : 'box', { border: mine ? red : line, borderRadius: '3px' }); });
        each(row, 'DeathNoticeBG', function(p) { set(p, victim ? 'victim' : 'box', { backgroundColor: victim ? '#4a2226' : '#141414', opacity: '0.85', boxShadow: 'none' }); });
        ['Attacker', 'Assister', 'Victim'].forEach(function(n) { font(id(row, n), { fontSize: '16px' }); });
    });

    // chat, hints and alerts
    var chat = id(root, 'HudChat');
    if (chat) {
        set(id(chat, 'ChatHistoryText'), 'font', { fontFamily: mono, fontSize: '15px', backgroundColor: bg });
        set(id(chat, 'ChatTextEntryBox'), 'font', { fontFamily: mono, fontSize: '16px' });
    }
    var hint = id(root, 'HudHintText');
    if (hint) {
        box(hint);
        font(id(hint, 'HintLabel'), { fontSize: '16px' });
    }
    font(id(id(root, 'HudAlerts'), 'AlertText'), { fontSize: '24px' });

    // end of the round
    var win = id(root, 'HudWinPanel');
    each(win, 'TeamBG__MainBG', function(p) { set(p, 'box', { backgroundColor: bg }); });
    each(win, 'WinPanelRow__Title', function(p) { set(p, 'box', { backgroundColor: bg }); });
    each(win, 'WinPanelRow__Body', function(p) { set(p, 'box', { backgroundColor: bg }); });
} catch (e) { $.Msg('nori hud: ' + e + '\n'); } }))JS";
