package io.github.nierrecomp;

import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/**
 * The launcher's texts in the device's language. Callers keep their Spanish and English pair (t(es, en)); the other
 * languages are looked up here by the English text, which falls back to English when a text has no translation.
 * Texts with a variable part take it through String.format (%s, %d), so the key stays the same.
 * The game picks its own text language (the "language" key of config.txt, or the device's). The second screen shows the game's
 * names between its own words, so those are in that language too (game(es, en)).
 */
final class Lang {
    // The columns of the table, after the English key.
    private static final String[] COLUMNS = {"fr", "de", "it", "pt", "ja", "ko", "zh-Hans", "zh-Hant"};
    private static final Map<String, String[]> TABLE = new HashMap<>();
    private static final String DEVICE = device();

    private Lang() {}

    /** The device's language as one of es, en and the table's columns (anything else: en). */
    static String device() {
        Locale l = Locale.getDefault();
        String lang = l.getLanguage();
        if (lang.equals("zh")) {
            String script = l.getScript(), country = l.getCountry();
            boolean traditional = script.equals("Hant")
                    || (script.isEmpty() && (country.equals("TW") || country.equals("HK") || country.equals("MO")));
            return traditional ? "zh-Hant" : "zh-Hans";
        }
        if (lang.equals("es") || lang.equals("en")) return lang;
        for (String c : COLUMNS)
            if (c.equals(lang)) return c;
        return "en";
    }

    static String t(String spanish, String english) { return in(DEVICE, spanish, english); }

    private static String in(String language, String spanish, String english) {
        if (language.equals("es")) return spanish;
        if (language.equals("en")) return english;
        String[] row = TABLE.get(english);
        if (row == null) return english;
        for (int k = 0; k < COLUMNS.length; k++)
            if (COLUMNS[k].equals(language)) return row[k];
        return english;
    }

    private static volatile String texts = DEVICE;  // the language of the game's texts

    /** @param setting config.txt's "language", null or "auto": the device's. */
    static void gameTexts(String setting) {
        texts = DEVICE;
        String s = setting == null ? "" : setting.trim().toLowerCase(Locale.ROOT);
        if (s.startsWith("es")) texts = "es";
        else if (s.startsWith("en")) texts = "en";
        else for (String c : COLUMNS) if (s.startsWith(c.toLowerCase(Locale.ROOT))) texts = c;
    }

    /** The same as t(), in the language of the game's texts: for what stands beside them. */
    static String game(String spanish, String english) { return in(texts, spanish, english); }

    static Locale gameLocale() { return Locale.forLanguageTag(texts); }

    static String f(String spanish, String english, Object... args) {
        return String.format(Locale.getDefault(), t(spanish, english), args);
    }

    private static void put(String english, String... others) {
        if (others.length != COLUMNS.length) throw new IllegalArgumentException(english);
        TABLE.put(english, others);
    }

    static {
        // The performance modes and the developer options
        put("Developer options",
                "Options de développement",
                "Entwickleroptionen",
                "Opzioni sviluppatore",
                "Opções de desenvolvedor",
                "開発者向けオプション",
                "개발자 옵션",
                "开发者选项",
                "開發者選項");
        put("Hidden (all at their normal values)",
                "Masquées (toutes à leur valeur normale)",
                "Ausgeblendet (alle auf ihren normalen Werten)",
                "Nascoste (tutte ai valori normali)",
                "Ocultas (todas no valor normal)",
                "非表示（すべて通常の値）",
                "숨김 (모두 기본값)",
                "隐藏（全部为正常值）",
                "隱藏（全部為正常值）");
        put("Shown (tests, and settings that are not needed to play)",
                "Affichées (tests et réglages inutiles pour jouer)",
                "Sichtbar (Tests und Einstellungen, die man zum Spielen nicht braucht)",
                "Visibili (test e impostazioni che non servono per giocare)",
                "Visíveis (testes e ajustes que não são necessários para jogar)",
                "表示（テストと、遊ぶのに必要のない設定）",
                "표시 (테스트와 플레이에 필요 없는 설정)",
                "显示（测试和玩游戏不需要的设置）",
                "顯示（測試和玩遊戲不需要的設定）");
        put("Frame generation: the screen still runs at 60 Hz. Restart the game to switch to 120 Hz.",
                "Génération d'images : l'écran fonctionne toujours à 60 Hz. Redémarrez le jeu pour passer à 120 Hz.",
                "Bildgenerierung: Der Bildschirm läuft noch mit 60 Hz. Starte das Spiel neu, um auf 120 Hz zu wechseln.",
                "Generazione di fotogrammi: lo schermo è ancora a 60 Hz. Riavvia il gioco per passare a 120 Hz.",
                "Geração de quadros: a tela ainda está em 60 Hz. Reinicie o jogo para mudar para 120 Hz.",
                "フレーム生成：画面がまだ60 Hzです。120 Hzにするにはゲームを再起動してください。",
                "프레임 생성: 화면이 아직 60Hz입니다. 120Hz로 바꾸려면 게임을 다시 시작하세요.",
                "帧生成：屏幕仍以 60 Hz 运行。请重新启动游戏以切换到 120 Hz。",
                "影格生成：螢幕仍以 60 Hz 執行。請重新啟動遊戲以切換到 120 Hz。");
        put("Frame generation: battery saver keeps the screen at 60 Hz. Turn it off.",
                "Génération d'images : l'économiseur de batterie garde l'écran à 60 Hz. Désactivez-le.",
                "Bildgenerierung: Der Energiesparmodus hält den Bildschirm bei 60 Hz. Schalte ihn aus.",
                "Generazione di fotogrammi: il risparmio energetico tiene lo schermo a 60 Hz. Disattivalo.",
                "Geração de quadros: a economia de bateria mantém a tela em 60 Hz. Desative-a.",
                "フレーム生成：バッテリーセーバーにより画面が60 Hzのままです。オフにしてください。",
                "프레임 생성: 절전 모드 때문에 화면이 60Hz로 유지됩니다. 꺼 주세요.",
                "帧生成：省电模式使屏幕保持在 60 Hz。请将其关闭。",
                "影格生成：省電模式使螢幕維持在 60 Hz。請將其關閉。");
        put("Frame generation: the screen stays at 60 Hz. Choose 120 Hz in Android's display settings.",
                "Génération d'images : l'écran reste à 60 Hz. Choisissez 120 Hz dans les réglages d'affichage d'Android.",
                "Bildgenerierung: Der Bildschirm bleibt bei 60 Hz. Wähle 120 Hz in den Anzeigeeinstellungen von Android.",
                "Generazione di fotogrammi: lo schermo resta a 60 Hz. Scegli 120 Hz nelle impostazioni schermo di Android.",
                "Geração de quadros: a tela continua em 60 Hz. Escolha 120 Hz nas configurações de tela do Android.",
                "フレーム生成：画面が60 Hzのままです。Androidのディスプレイ設定で120 Hzを選んでください。",
                "프레임 생성: 화면이 60Hz로 유지됩니다. Android 디스플레이 설정에서 120Hz를 선택하세요.",
                "帧生成：屏幕仍为 60 Hz。请在 Android 的显示设置中选择 120 Hz。",
                "影格生成：螢幕仍為 60 Hz。請在 Android 的顯示設定中選擇 120 Hz。");
        put("Performance mode",
                "Mode de performances",
                "Leistungsmodus",
                "Modalità prestazioni",
                "Modo de desempenho",
                "パフォーマンスモード",
                "성능 모드",
                "性能模式",
                "效能模式");
        put("Your own settings (changed one by one)",
                "Vos propres réglages (modifiés un par un)",
                "Eigene Einstellungen (einzeln geändert)",
                "Impostazioni personali (cambiate una a una)",
                "Seus próprios ajustes (mudados um a um)",
                "自分の設定（個別に変更）",
                "직접 설정 (하나씩 변경)",
                "自定义（逐项更改）",
                "自訂（逐項更改）");
        put("30 fps (the safest on any device)",
                "30 fps (le plus sûr sur tout appareil)",
                "30 fps (auf jedem Gerät am sichersten)",
                "30 fps (la scelta più sicura su ogni dispositivo)",
                "30 fps (o mais seguro em qualquer aparelho)",
                "30 fps（どの端末でも最も安全）",
                "30 fps (모든 기기에서 가장 안전)",
                "30 fps（在任何设备上最稳妥）",
                "30 fps（在任何裝置上最穩妥）");
        put("40 fps (on an AYN Thor nearly a third less power than at 60)",
                "40 fps (sur une AYN Thor, près d'un tiers de consommation en moins qu'à 60)",
                "40 fps (auf einem AYN Thor fast ein Drittel weniger Verbrauch als bei 60)",
                "40 fps (su AYN Thor quasi un terzo di consumo in meno che a 60)",
                "40 fps (no AYN Thor, quase um terço menos de consumo que a 60)",
                "40 fps（AYN Thorでは60 fpsより消費電力が約3割減）",
                "40 fps (AYN Thor에서 60 fps보다 전력 약 30% 감소)",
                "40 fps（在 AYN Thor 上比 60 fps 省电近三分之一）",
                "40 fps（在 AYN Thor 上比 60 fps 省電近三分之一）");
        put("60 fps (recommended for AYN Thor and similar)",
                "60 fps (recommandé pour AYN Thor et similaires)",
                "60 fps (empfohlen für AYN Thor und ähnliche)",
                "60 fps (consigliato per AYN Thor e simili)",
                "60 fps (recomendado para AYN Thor e similares)",
                "60 fps（AYN Thorと同等の端末におすすめ）",
                "60 fps (AYN Thor 및 유사 기기에 권장)",
                "60 fps（推荐用于 AYN Thor 及同类设备）",
                "60 fps（建議用於 AYN Thor 及同類裝置）");
        put("Standard (720p; the safest on any device)",
                "Standard (720p ; le plus sûr sur tout appareil)",
                "Standard (720p; auf jedem Gerät am sichersten)",
                "Standard (720p; la più sicura su ogni dispositivo)",
                "Padrão (720p; o mais seguro em qualquer aparelho)",
                "標準（720p、どの端末でも最も安全）",
                "표준 (720p, 모든 기기에서 가장 안전)",
                "标准（720p；在任何设备上最稳妥）",
                "標準（720p；在任何裝置上最穩妥）");
        put("Battery saver (3D always at 70% of 1080p; less power than \"Balanced\")",
                "Économie de batterie (3D toujours à 70 % de 1080p ; moins de consommation que « Équilibré »)",
                "Akku sparen (3D immer mit 70 % von 1080p; weniger Verbrauch als „Ausgewogen“)",
                "Risparmio batteria (3D sempre al 70% di 1080p; meno consumo di «Bilanciata»)",
                "Economia de bateria (3D sempre a 70% de 1080p; menos consumo que \"Equilibrado\")",
                "バッテリー節約（3Dは常に1080pの70%、「バランス」より省電力）",
                "배터리 절약 (3D는 항상 1080p의 70%, \"균형\"보다 전력 절약)",
                "省电（3D 始终为 1080p 的 70%；比“均衡”更省电）",
                "省電（3D 一律為 1080p 的 70%；比「均衡」更省電）");
        put("Battery saver with frame generation (40 fps, 3D always at 70%; on an AYN Thor about a quarter less power than 60 fps)",
                "Économie de batterie avec génération d'images (40 fps, 3D toujours à 70 % ; sur une AYN Thor, environ un quart de consommation en moins qu'à 60 fps)",
                "Akku sparen mit Bildgenerierung (40 fps, 3D immer mit 70 %; auf einem AYN Thor etwa ein Viertel weniger Verbrauch als bei 60 fps)",
                "Risparmio batteria con generazione di fotogrammi (40 fps, 3D sempre al 70%; su AYN Thor circa un quarto di consumo in meno che a 60 fps)",
                "Economia de bateria com geração de quadros (40 fps, 3D sempre a 70%; no AYN Thor, cerca de um quarto menos de consumo que a 60 fps)",
                "バッテリー節約＋フレーム生成（40 fps、3Dは常に70%、AYN Thorでは60 fpsより消費電力が約4分の1減）",
                "배터리 절약 + 프레임 생성 (40 fps, 3D는 항상 70%, AYN Thor에서 60 fps보다 전력 약 25% 감소)",
                "省电加帧生成（40 fps，3D 始终为 70%；在 AYN Thor 上比 60 fps 省电约四分之一）",
                "省電加影格生成（40 fps，3D 一律為 70%；在 AYN Thor 上比 60 fps 省電約四分之一）");
        put("Balanced (3D at 70 to 100% of 1080p; recommended for AYN Thor and similar)",
                "Équilibré (3D de 70 à 100 % de 1080p ; recommandé pour AYN Thor et similaires)",
                "Ausgewogen (3D mit 70 bis 100 % von 1080p; empfohlen für AYN Thor und ähnliche)",
                "Bilanciata (3D dal 70 al 100% di 1080p; consigliata per AYN Thor e simili)",
                "Equilibrado (3D de 70 a 100% de 1080p; recomendado para AYN Thor e similares)",
                "バランス（3Dは1080pの70～100%、AYN Thorと同等の端末におすすめ）",
                "균형 (3D는 1080p의 70~100%, AYN Thor 및 유사 기기에 권장)",
                "均衡（3D 为 1080p 的 70% 至 100%；推荐用于 AYN Thor 及同类设备）",
                "均衡（3D 為 1080p 的 70% 至 100%；建議用於 AYN Thor 及同類裝置）");
        put("Smoothest (3D at 50%; softer picture, fewer dips)",
                "Le plus fluide (3D à 50 % ; image plus douce, moins de chutes)",
                "Am flüssigsten (3D mit 50 %; weicheres Bild, weniger Einbrüche)",
                "Massima fluidità (3D al 50%; immagine più morbida, meno cali)",
                "Mais fluido (3D a 50%; imagem mais suave, menos quedas)",
                "最もなめらか（3Dは50%、画像は柔らかめで落ち込みが少ない）",
                "가장 부드럽게 (3D 50%, 화면은 흐릿하지만 프레임 저하 감소)",
                "最流畅（3D 为 50%；画面较柔和，掉帧更少）",
                "最流暢（3D 為 50%；畫面較柔和，掉幀更少）");
        put("Frame generation (experimental)",
                "Génération d'images (expérimental)",
                "Bildgenerierung (experimentell)",
                "Generazione di fotogrammi (sperimentale)",
                "Geração de quadros (experimental)",
                "フレーム生成（実験的）",
                "프레임 생성 (실험적)",
                "帧生成（实验性）",
                "影格生成（實驗性）");
        put("On (60 fps looks like 120, and 30 like 60; controls react slightly later, and it pauses in the most demanding places)",
                "Activée (60 fps paraissent 120, et 30 paraissent 60 ; les commandes réagissent un peu plus tard, et elle se met en pause aux endroits les plus exigeants)",
                "Ein (60 fps wirken wie 120 und 30 wie 60; die Steuerung reagiert etwas später, und an den anspruchsvollsten Stellen pausiert es)",
                "Attiva (60 fps sembrano 120 e 30 sembrano 60; i comandi rispondono un po' più tardi e si sospende nei punti più impegnativi)",
                "Ativada (60 fps parecem 120, e 30 parecem 60; os controles respondem um pouco mais tarde, e ela pausa nos lugares mais exigentes)",
                "オン（60 fpsが120 fps、30 fpsが60 fpsのように見える。操作の反応がわずかに遅れ、負荷が特に高い場所では一時停止）",
                "켜기 (60 fps가 120처럼, 30 fps가 60처럼 보임, 조작 반응이 약간 늦어지고 부하가 가장 큰 곳에서는 일시 중지)",
                "开启（60 fps 看起来像 120，30 像 60；操作反应稍慢，在负载最高的地方会暂停）",
                "開啟（60 fps 看起來像 120，30 像 60；操作反應稍慢，在負載最高的地方會暫停）");
        put("Makes motion look smoother. Needs the screen at 120 Hz and uses more battery.",
                "Rend les mouvements plus fluides. Nécessite l'écran à 120 Hz et consomme plus de batterie.",
                "Lässt Bewegungen flüssiger wirken. Braucht den Bildschirm auf 120 Hz und verbraucht mehr Akku.",
                "Rende i movimenti più fluidi. Richiede lo schermo a 120 Hz e consuma più batteria.",
                "Deixa os movimentos mais fluidos. Precisa da tela em 120 Hz e gasta mais bateria.",
                "動きがよりなめらかに見えます。画面を120 Hzにする必要があり、バッテリーの消費が増えます。",
                "움직임이 더 부드러워 보입니다. 화면이 120 Hz여야 하며 배터리를 더 사용합니다.",
                "让动作看起来更流畅。需要屏幕为 120 Hz，耗电更多。",
                "讓動作看起來更流暢。需要螢幕為 120 Hz，耗電更多。");
        put("Makes motion look smoother and uses more battery. On this screen, without 120 Hz, it only works at 30 fps.",
                "Rend les mouvements plus fluides et consomme plus de batterie. Sur cet écran, sans 120 Hz, cela ne fonctionne qu'à 30 fps.",
                "Lässt Bewegungen flüssiger wirken und verbraucht mehr Akku. Auf diesem Bildschirm ohne 120 Hz geht das nur bei 30 fps.",
                "Rende i movimenti più fluidi e consuma più batteria. Su questo schermo, senza 120 Hz, funziona solo a 30 fps.",
                "Deixa os movimentos mais fluidos e gasta mais bateria. Nesta tela, sem 120 Hz, só funciona a 30 fps.",
                "動きがよりなめらかに見えますが、バッテリーの消費が増えます。120 Hzに対応しないこの画面では、30 fpsでのみ機能します。",
                "움직임이 더 부드러워 보이지만 배터리를 더 사용합니다. 120 Hz를 지원하지 않는 이 화면에서는 30 fps에서만 작동합니다.",
                "让动作看起来更流畅，但耗电更多。此屏幕不支持 120 Hz，仅在 30 fps 时有效。",
                "讓動作看起來更流暢，但耗電更多。此螢幕不支援 120 Hz，僅在 30 fps 時有效。");
        put("Full 1080p (3D always at 100%; sharper, more power and more dips)",
                "1080p complet (3D toujours à 100 % ; plus net, plus de consommation et de chutes)",
                "Volles 1080p (3D immer mit 100 %; schärfer, mehr Verbrauch und mehr Einbrüche)",
                "1080p pieno (3D sempre al 100%; più nitido, più consumo e più cali)",
                "1080p completo (3D sempre a 100%; mais nítido, mais consumo e mais quedas)",
                "フル1080p（3Dは常に100%、より鮮明だが消費電力と落ち込みが増える）",
                "풀 1080p (3D 항상 100%, 더 선명하지만 전력 소모와 프레임 저하 증가)",
                "完整 1080p（3D 始终为 100%；更清晰，但更耗电、掉帧更多）",
                "完整 1080p（3D 一律為 100%；更清晰，但更耗電、掉幀更多）");
        put("Each mode sets the resolution and several settings under \"Advanced performance\" together.",
                "Chaque mode règle ensemble la résolution et plusieurs réglages de « Performances avancées ».",
                "Jeder Modus stellt die Auflösung und mehrere Einstellungen unter „Erweiterte Leistung“ zusammen ein.",
                "Ogni modalità imposta insieme la risoluzione e varie voci di «Prestazioni avanzate».",
                "Cada modo define de uma vez a resolução e vários ajustes de \"Desempenho avançado\".",
                "各モードは、解像度と「高度なパフォーマンス」の複数の設定をまとめて変更します。",
                "각 모드는 해상도와 '고급 성능'의 여러 설정을 한꺼번에 바꿉니다.",
                "每种模式会同时设置分辨率和“高级性能”里的多项设置。",
                "每種模式會同時設定解析度和「進階效能」裡的多項設定。");
        put("Part of it changes with the next start of the game",
                "Une partie prend effet au prochain démarrage du jeu",
                "Ein Teil gilt erst ab dem nächsten Start des Spiels",
                "Una parte cambia dal prossimo avvio del gioco",
                "Uma parte muda no próximo início do jogo",
                "一部は次回のゲーム起動時に反映",
                "일부는 다음 게임 시작부터 적용",
                "部分设置在下次启动游戏时生效",
                "部分設定在下次啟動遊戲時生效");
        put("Settings for the AYN Thor turned on. What you had changed yourself stays as it was. The mode can be changed under \"Performance\".",
                "Réglages pour l'AYN Thor activés. Ce que vous aviez modifié reste tel quel. Le mode se change dans « Performances ».",
                "Einstellungen für den AYN Thor eingeschaltet. Was du selbst geändert hattest, bleibt, wie es war. Den Modus änderst du unter „Leistung“.",
                "Impostazioni per AYN Thor attivate. Ciò che avevi modificato resta com'era. La modalità si cambia in «Prestazioni».",
                "Ajustes para o AYN Thor ativados. O que você já tinha mudado continua igual. O modo pode ser mudado em \"Desempenho\".",
                "AYN Thor 用の設定を有効にしました。自分で変更した項目はそのままです。モードは「パフォーマンス」で変更できます。",
                "AYN Thor용 설정을 켰습니다. 직접 바꾼 항목은 그대로입니다. 모드는 '성능'에서 바꿀 수 있습니다.",
                "已开启 AYN Thor 的设置。你自己改过的项目保持不变。模式可在“性能”里更改。",
                "已開啟 AYN Thor 的設定。你自己改過的項目保持不變。模式可在「效能」裡更改。");
        // The categories
        put("Game setup", "Préparation du jeu", "Spiel einrichten", "Preparazione del gioco", "Preparação do jogo", "ゲームの準備", "게임 준비", "游戏准备", "遊戲準備");
        put("Game and app", "Jeu et application", "Spiel und App", "Gioco e app", "Jogo e app", "ゲームとアプリ", "게임 및 앱", "游戏与应用", "遊戲與應用程式");
        put("Picture", "Image", "Bild", "Immagine", "Imagem", "画面", "화면", "画面", "畫面");
        put("Performance", "Performances", "Leistung", "Prestazioni", "Desempenho", "パフォーマンス", "성능", "性能", "效能");
        put("Controls", "Commandes", "Steuerung", "Comandi", "Controles", "操作", "조작", "操作", "操作");
        put("Second screen", "Second écran", "Zweiter Bildschirm", "Secondo schermo", "Segunda tela", "2画面目", "보조 화면", "第二屏幕", "第二螢幕");
        put("Advanced performance", "Performances avancées", "Erweiterte Leistung", "Prestazioni avanzate", "Desempenho avançado", "高度なパフォーマンス", "고급 성능", "高级性能", "進階效能");
        put("Saves and mods", "Sauvegardes et mods", "Spielstände und Mods", "Salvataggi e mod", "Saves e mods", "セーブデータとMod", "저장 데이터 및 모드", "存档与模组", "存檔與模組");
        // Automatic backups of the saves
        put("Automatic backups", "Sauvegardes automatiques", "Automatische Sicherungen", "Backup automatici", "Backups automáticos", "自動バックアップ", "자동 백업", "自动备份", "自動備份");
        put("None yet", "Aucune pour l'instant", "Noch keine", "Ancora nessuno", "Nenhum ainda", "まだありません", "아직 없음", "暂无", "尚無");
        put("Each time you save in the game, the app makes a copy of your saves. The last %d are kept. Choose one to restore it.", "Chaque fois que vous sauvegardez dans le jeu, l'application fait une copie de vos sauvegardes. Les %d dernières sont conservées. Choisissez-en une pour la restaurer.", "Jedes Mal, wenn du im Spiel speicherst, macht die App eine Kopie deiner Spielstände. Die letzten %d bleiben erhalten. Wähle eine aus, um sie wiederherzustellen.", "Ogni volta che salvi nel gioco, l'app fa una copia dei tuoi salvataggi. Restano le ultime %d. Scegline una per ripristinarla.", "Sempre que você salva no jogo, o app faz uma cópia dos seus saves. As últimas %d são mantidas. Escolha uma para restaurá-la.", "ゲームでセーブするたびに、セーブデータのコピーを作成します。最新の%d件が残ります。復元するものを選んでください。", "게임에서 저장할 때마다 앱이 저장 데이터의 사본을 만듭니다. 최근 %d개가 보관됩니다. 복원할 사본을 선택하세요.", "每次在游戏中存档时，应用都会复制一份你的存档，保留最近 %d 份。选择一份即可恢复。", "每次在遊戲中存檔時，應用程式都會複製一份你的存檔，保留最近 %d 份。選擇一份即可還原。");
        put("Restore a backup", "Restaurer une copie", "Sicherung wiederherstellen", "Ripristina un backup", "Restaurar um backup", "バックアップを復元", "백업 복원", "恢复备份", "還原備份");
        put("The game is still running. Close it before you restore a backup.", "Le jeu est encore ouvert. Fermez-le avant de restaurer une copie.", "Das Spiel läuft noch. Schließe es, bevor du eine Sicherung wiederherstellst.", "Il gioco è ancora aperto. Chiudilo prima di ripristinare un backup.", "O jogo ainda está aberto. Feche-o antes de restaurar um backup.", "ゲームがまだ起動しています。復元する前に終了してください。", "게임이 아직 실행 중입니다. 백업을 복원하기 전에 종료하세요.", "游戏仍在运行。请先关闭游戏再恢复备份。", "遊戲仍在執行。請先關閉遊戲再還原備份。");
        put("All your saves go back to how they were on %s. Your current ones are backed up first, and appear in this list too.", "Toutes vos sauvegardes reviennent à leur état du %s. Les actuelles sont copiées avant, et apparaissent aussi dans cette liste.", "Alle deine Spielstände werden auf den Stand vom %s zurückgesetzt. Die jetzigen werden vorher gesichert und stehen dann auch in dieser Liste.", "Tutti i tuoi salvataggi tornano com'erano il %s. Prima viene fatto un backup di quelli attuali, che compare anche in questo elenco.", "Todos os seus saves voltam a ficar como estavam em %s. Antes é feito um backup dos atuais, que também aparece nesta lista.", "すべてのセーブデータを%sの状態に戻します。現在のセーブデータは先にバックアップされ、この一覧にも表示されます。", "모든 저장 데이터를 %s 상태로 되돌립니다. 현재 저장 데이터는 먼저 백업되며 이 목록에도 표시됩니다.", "所有存档都会恢复到 %s 的状态。会先备份当前的存档，备份也会出现在此列表中。", "所有存檔都會還原到 %s 的狀態。會先備份目前的存檔，備份也會出現在此清單中。");
        put("Restore", "Restaurer", "Wiederherstellen", "Ripristina", "Restaurar", "復元", "복원", "恢复", "還原");
        put("Saves restored", "Sauvegardes restaurées", "Spielstände wiederhergestellt", "Salvataggi ripristinati", "Saves restaurados", "セーブデータを復元しました", "저장 데이터를 복원했습니다", "存档已恢复", "存檔已還原");
        put("The game loads them at its next start.", "Le jeu les charge à son prochain démarrage.", "Das Spiel lädt sie beim nächsten Start.", "Il gioco li carica al prossimo avvio.", "O jogo os carrega no próximo início.", "次回のゲーム起動時に読み込まれます。", "다음에 게임을 시작할 때 불러옵니다.", "游戏下次启动时会载入。", "遊戲下次啟動時會載入。");
        put("Restore failed", "Échec de la restauration", "Wiederherstellung fehlgeschlagen", "Ripristino non riuscito", "Falha ao restaurar", "復元に失敗しました", "복원 실패", "恢复失败", "還原失敗");
        put("Quick", "Accès rapide", "Schnellzugriff", "Accesso rapido", "Acesso rápido", "クイック", "빠른 설정", "快捷", "快捷");
        put("From the next start of the game", "Dès le prochain démarrage du jeu", "Ab dem nächsten Start des Spiels", "Dal prossimo avvio del gioco", "A partir do próximo início do jogo", "次回のゲーム起動から", "다음 게임 시작부터", "从下次启动游戏起", "從下次啟動遊戲起");
        put("Could not be saved", "Impossible d'enregistrer", "Konnte nicht gespeichert werden", "Impossibile salvare", "Não foi possível salvar", "保存できませんでした", "저장하지 못했습니다", "无法保存", "無法儲存");
        put("Close", "Fermer", "Schließen", "Chiudi", "Fechar", "閉じる", "닫기", "关闭", "關閉");
        put("Changes with the next start of the game", "Prend effet au prochain démarrage du jeu", "Gilt ab dem nächsten Start des Spiels", "Cambia dal prossimo avvio del gioco", "Muda no próximo início do jogo", "次回のゲーム起動時に反映", "다음 게임 시작부터 적용", "下次启动游戏时生效", "下次啟動遊戲時生效");
        // Options
        put("Text and subtitle language", "Langue des textes et sous-titres", "Sprache für Texte und Untertitel",
                "Lingua di testi e sottotitoli", "Idioma dos textos e legendas", "テキストと字幕の言語", "텍스트 및 자막 언어",
                "文本和字幕语言", "文字與字幕語言");
        put("Automatic (device language)", "Automatique (langue de l'appareil)", "Automatisch (Gerätesprache)",
                "Automatica (lingua del dispositivo)", "Automático (idioma do dispositivo)", "自動（端末の言語）",
                "자동 (기기 언어)", "自动（设备语言）", "自動（裝置語言）");
        put("Resolution", "Résolution", "Auflösung", "Risoluzione", "Resolução", "解像度", "해상도", "分辨率", "解析度");
        put("Graphics", "Graphismes", "Grafik", "Grafica", "Gráficos", "グラフィック", "그래픽", "画质", "畫質");
        put("Low", "Bas", "Niedrig", "Bassa", "Baixo", "低", "낮음", "低", "低");
        put("Medium", "Moyens", "Mittel", "Media", "Médio", "中", "중간", "中", "中");
        put("High", "Élevés", "Hoch", "Alta", "Alto", "高", "높음", "高", "高");
        put("Frame rate", "Images par seconde", "Bildrate", "Fotogrammi al secondo", "Quadros por segundo",
                "フレームレート", "프레임 레이트", "帧率", "影格率");
        put("Shadows", "Ombres", "Schatten", "Ombre", "Sombras", "影", "그림자", "阴影", "陰影");
        put("Off", "Désactivé", "Aus", "Disattivato", "Desativado", "オフ", "끔", "关", "關");
        put("Fullscreen (stretch)", "Plein écran (étirer)", "Vollbild (strecken)", "Schermo intero (allarga)", "Tela cheia (esticar)", "全画面（引き伸ばし）", "전체 화면 (늘이기)", "全屏（拉伸）", "全螢幕（拉伸）");
        put("On", "Activé", "An", "Attivato", "Ativado", "オン", "켬", "开", "開");
        put("FPS counter", "Compteur de FPS", "FPS-Anzeige", "Contatore FPS", "Contador de FPS", "FPS表示", "FPS 표시",
                "帧率显示", "FPS 顯示");
        put("On-screen controls", "Commandes tactiles", "Touch-Steuerung", "Comandi touch", "Controles na tela",
                "タッチ操作", "터치 컨트롤", "触屏按键", "觸控按鍵");
        put("Button size", "Taille des boutons", "Tastengröße", "Dimensione dei pulsanti", "Tamanho dos botões",
                "ボタンの大きさ", "버튼 크기", "按键大小", "按鍵大小");
        put("Small", "Petite", "Klein", "Piccola", "Pequeno", "小", "작게", "小", "小");
        put("Normal", "Normale", "Normal", "Normale", "Normal", "標準", "보통", "标准", "標準");
        put("Large", "Grande", "Groß", "Grande", "Grande", "大", "크게", "大", "大");
        put("Button opacity", "Opacité des boutons", "Deckkraft der Tasten", "Opacità dei pulsanti",
                "Opacidade dos botões", "ボタンの不透明度", "버튼 불투명도", "按键不透明度", "按鍵不透明度");
        put("Controls position", "Position des commandes", "Position der Steuerung", "Posizione dei comandi",
                "Posição dos controles", "操作ボタンの配置", "컨트롤 위치", "按键位置", "按鍵位置");
        put("Move", "Déplacer", "Verschieben", "Sposta", "Mover", "移動", "이동", "移动", "移動");
        put("Saves", "Sauvegardes", "Spielstände", "Salvataggi", "Jogos salvos", "セーブデータ", "저장 데이터", "存档",
                "存檔");
        put("Import", "Importer", "Importieren", "Importa", "Importar", "インポート", "가져오기", "导入", "匯入");
        put("Export", "Exporter", "Exportieren", "Esporta", "Exportar", "エクスポート", "내보내기", "导出", "匯出");
        put("Mods", "Mods", "Mods", "Mod", "Mods", "MOD", "모드", "模组", "模組");
        put("Install", "Installer", "Installieren", "Installa", "Instalar", "インストール", "설치", "安装", "安裝");
        put("Manage", "Gérer", "Verwalten", "Gestisci", "Gerenciar", "管理", "관리", "管理", "管理");
        put("Bloom", "Bloom", "Bloom", "Bloom", "Bloom", "ブルーム", "블룸", "泛光", "泛光");
        put("On (normal)", "Activé (normal)", "An (normal)", "Attivato (normale)", "Ativado (normal)", "オン（通常）",
                "켬 (기본)", "开（正常）", "開（正常）");
        put("Touch stick sensitivity", "Sensibilité du stick tactile", "Empfindlichkeit des Touch-Sticks",
                "Sensibilità della levetta touch", "Sensibilidade do analógico na tela", "タッチスティックの感度",
                "터치 스틱 감도", "触屏摇杆灵敏度", "觸控搖桿靈敏度");
        put("Touch camera sensitivity", "Sensibilité de la caméra tactile", "Empfindlichkeit der Touch-Kamera",
                "Sensibilità della telecamera touch", "Sensibilidade da câmera na tela", "タッチカメラの感度",
                "터치 카메라 감도", "触屏视角灵敏度", "觸控視角靈敏度");
        put("Physical gamepad buttons", "Boutons de la manette", "Tasten des Controllers", "Pulsanti del controller",
                "Botões do controle físico", "コントローラーのボタン配置", "게임패드 버튼 배치", "实体手柄按键",
                "實體手把按鍵");
        put("Nintendo (A right, B down)", "Nintendo (A à droite, B en bas)", "Nintendo (A rechts, B unten)",
                "Nintendo (A a destra, B in basso)", "Nintendo (A à direita, B embaixo)", "Nintendo（A が右、B が下）",
                "Nintendo (A 오른쪽, B 아래)", "Nintendo（A 在右，B 在下）", "Nintendo（A 在右，B 在下）");
        put("Xbox / PC (A down, B right)", "Xbox / PC (A en bas, B à droite)", "Xbox / PC (A unten, B rechts)",
                "Xbox / PC (A in basso, B a destra)", "Xbox / PC (A embaixo, B à direita)", "Xbox / PC（A が下、B が右）",
                "Xbox / PC (A 아래, B 오른쪽)", "Xbox / PC（A 在下，B 在右）", "Xbox / PC（A 在下，B 在右）");
        put("Debug logs", "Journaux de débogage", "Debug-Protokolle", "Log di debug", "Registros de depuração",
                "デバッグログ", "디버그 로그", "调试日志", "除錯記錄");
        put("Export logs", "Exporter les journaux", "Protokolle exportieren", "Esporta i log", "Exportar registros",
                "ログをエクスポート", "로그 내보내기", "导出日志", "匯出記錄");
        // Status and the play button
        put("All-files access is needed to read the game data.",
                "L'accès à tous les fichiers est nécessaire pour lire les données du jeu.",
                "Für die Spieldaten wird Zugriff auf alle Dateien benötigt.",
                "Serve l'accesso a tutti i file per leggere i dati del gioco.",
                "É preciso o acesso a todos os arquivos para ler os dados do jogo.",
                "ゲームデータを読み込むには、すべてのファイルへのアクセス許可が必要です。",
                "게임 데이터를 읽으려면 모든 파일 액세스 권한이 필요합니다.",
                "需要“所有文件访问权限”才能读取游戏数据。",
                "需要「所有檔案存取權」才能讀取遊戲資料。");
        put("Grant access", "Autoriser l'accès", "Zugriff erlauben", "Concedi l'accesso", "Permitir acesso",
                "アクセスを許可", "액세스 허용", "授予权限", "授予權限");
        put("Game data missing in Internal storage/%s: %s. Prepare it on the PC from your own copy of the game and copy it there.",
                "Données du jeu manquantes dans Stockage interne/%s : %s. Préparez-les sur le PC à partir de votre propre copie du jeu et copiez-les là.",
                "Spieldaten fehlen in Interner Speicher/%s: %s. Bereite sie am PC aus deiner eigenen Kopie des Spiels vor und kopiere sie dorthin.",
                "Mancano dati del gioco in Memoria interna/%s: %s. Preparali sul PC dalla tua copia del gioco e copiali lì.",
                "Faltam dados do jogo em Armazenamento interno/%s: %s. Prepare-os no PC a partir da sua própria cópia do jogo e copie-os para lá.",
                "内部ストレージ/%s にゲームデータがありません：%s。ご自身のゲームから PC で用意し、そこへコピーしてください。",
                "내부 저장소/%s 에 게임 데이터가 없습니다: %s. 본인 소유 게임으로 PC에서 준비한 뒤 그곳에 복사하세요.",
                "内部存储/%s 中缺少游戏数据：%s。请在电脑上用你自己的游戏副本准备好，再复制到那里。",
                "內部儲存空間/%s 中缺少遊戲資料：%s。請在電腦上用你自己的遊戲副本準備好，再複製到那裡。");
        put("Internal storage/%s/exefs/main is not NieR Automata 1.0.3 (build %s). Copy the exefs of the game's version 1.0.3.",
                "Stockage interne/%s/exefs/main n'est pas NieR Automata 1.0.3 (build %s). Copiez l'exefs de la version 1.0.3 du jeu.",
                "Interner Speicher/%s/exefs/main ist nicht NieR Automata 1.0.3 (Build %s). Kopiere das exefs der Spielversion 1.0.3.",
                "Memoria interna/%s/exefs/main non è NieR Automata 1.0.3 (build %s). Copia l'exefs della versione 1.0.3 del gioco.",
                "Armazenamento interno/%s/exefs/main não é NieR Automata 1.0.3 (build %s). Copie o exefs da versão 1.0.3 do jogo.",
                "内部ストレージ/%s/exefs/main は NieR Automata 1.0.3 ではありません（ビルド %s）。ゲームのバージョン 1.0.3 の exefs をコピーしてください。",
                "내부 저장소/%s/exefs/main 은(는) NieR Automata 1.0.3 이 아닙니다(빌드 %s). 게임 버전 1.0.3 의 exefs 를 복사하세요.",
                "内部存储/%s/exefs/main 不是 NieR Automata 1.0.3（版本 %s）。请复制游戏 1.0.3 版本的 exefs。",
                "內部儲存空間/%s/exefs/main 不是 NieR Automata 1.0.3（版本 %s）。請複製遊戲 1.0.3 版本的 exefs。");
        put("Look again", "Chercher à nouveau", "Erneut suchen", "Cerca di nuovo", "Procurar de novo", "再検索",
                "다시 찾기", "重新查找", "重新尋找");
        put("Data ready: %s", "Données prêtes : %s", "Daten bereit: %s", "Dati pronti: %s", "Dados prontos: %s",
                "データ準備完了：%s", "데이터 준비됨: %s", "数据就绪：%s", "資料就緒：%s");
        put("Play", "Jouer", "Spielen", "Gioca", "Jogar", "プレイ", "플레이", "开始游戏", "開始遊戲");
        // Saves
        put("Import saves", "Importer des sauvegardes", "Spielstände importieren", "Importa salvataggi",
                "Importar jogos salvos", "セーブデータのインポート", "저장 데이터 가져오기", "导入存档", "匯入存檔");
        put("Pick a ZIP file or a folder with NieR Automata saves (the GameData and SlotData_0, SlotData_1... files, as "
                        + "JKSV or Checkpoint export them, or the ZIP the Export button makes). Your current saves are "
                        + "copied aside first.",
                "Choisissez un fichier ZIP ou un dossier avec des sauvegardes de NieR Automata (les fichiers GameData et "
                        + "SlotData_0, SlotData_1..., tels que JKSV ou Checkpoint les exportent, ou le ZIP créé par le "
                        + "bouton Exporter). Vos sauvegardes actuelles sont copiées à part avant.",
                "Wähle eine ZIP-Datei oder einen Ordner mit Spielständen von NieR Automata (die Dateien GameData und "
                        + "SlotData_0, SlotData_1..., wie JKSV oder Checkpoint sie exportieren, oder die ZIP-Datei der "
                        + "Exportieren-Taste). Deine aktuellen Spielstände werden vorher gesichert.",
                "Scegli un file ZIP o una cartella con salvataggi di NieR Automata (i file GameData e SlotData_0, "
                        + "SlotData_1..., come li esportano JKSV o Checkpoint, o lo ZIP creato dal pulsante Esporta). "
                        + "Prima viene fatta una copia dei salvataggi attuali.",
                "Escolha um arquivo ZIP ou uma pasta com jogos salvos de NieR Automata (os arquivos GameData e "
                        + "SlotData_0, SlotData_1..., como o JKSV ou o Checkpoint exportam, ou o ZIP que o botão "
                        + "Exportar cria). Antes, é feita uma cópia dos seus jogos salvos atuais.",
                "NieR Automata のセーブデータが入った ZIP ファイルまたはフォルダを選んでください（JKSV や Checkpoint "
                        + "が書き出す GameData と SlotData_0、SlotData_1…のファイル、またはエクスポートボタンで作った "
                        + "ZIP）。先に現在のセーブデータのコピーを取ります。",
                "NieR Automata 저장 데이터가 든 ZIP 파일이나 폴더를 선택하세요 (JKSV나 Checkpoint가 내보내는 GameData "
                        + "및 SlotData_0, SlotData_1... 파일, 또는 내보내기 버튼으로 만든 ZIP). 먼저 현재 저장 데이터를 "
                        + "따로 복사해 둡니다.",
                "请选择包含 NieR Automata 存档的 ZIP 文件或文件夹（JKSV 或 Checkpoint 导出的 GameData 和 "
                        + "SlotData_0、SlotData_1… 文件，或“导出”按钮生成的 ZIP）。会先备份你当前的存档。",
                "請選擇包含 NieR Automata 存檔的 ZIP 檔案或資料夾（JKSV 或 Checkpoint 匯出的 GameData 和 "
                        + "SlotData_0、SlotData_1… 檔案，或「匯出」按鈕產生的 ZIP）。會先備份你目前的存檔。");
        put("ZIP file", "Fichier ZIP", "ZIP-Datei", "File ZIP", "Arquivo ZIP", "ZIP ファイル", "ZIP 파일", "ZIP 文件",
                "ZIP 檔案");
        put("Folder", "Dossier", "Ordner", "Cartella", "Pasta", "フォルダ", "폴더", "文件夹", "資料夾");
        put("Cancel", "Annuler", "Abbrechen", "Annulla", "Cancelar", "キャンセル", "취소", "取消", "取消");
        put("No saves found", "Aucune sauvegarde trouvée", "Keine Spielstände gefunden", "Nessun salvataggio trovato",
                "Nenhum jogo salvo encontrado", "セーブデータが見つかりません", "저장 데이터를 찾을 수 없음", "未找到存档",
                "找不到存檔");
        put("No NieR Automata saves there: look for the GameData or SlotData_0, SlotData_1... files.",
                "Aucune sauvegarde de NieR Automata ici : cherchez les fichiers GameData ou SlotData_0, SlotData_1...",
                "Dort sind keine Spielstände von NieR Automata: suche die Dateien GameData oder SlotData_0, SlotData_1...",
                "Lì non ci sono salvataggi di NieR Automata: cerca i file GameData o SlotData_0, SlotData_1...",
                "Não há jogos salvos de NieR Automata aí: procure os arquivos GameData ou SlotData_0, SlotData_1...",
                "そこには NieR Automata のセーブデータがありません。GameData または SlotData_0、SlotData_1…のファイルを探してください。",
                "그곳에는 NieR Automata 저장 데이터가 없습니다. GameData 또는 SlotData_0, SlotData_1... 파일을 찾으세요.",
                "那里没有 NieR Automata 的存档：请找 GameData 或 SlotData_0、SlotData_1… 文件。",
                "那裡沒有 NieR Automata 的存檔：請找 GameData 或 SlotData_0、SlotData_1… 檔案。");
        put("\n\nYour previous saves are in user/%s.", "\n\nVos sauvegardes précédentes sont dans user/%s.",
                "\n\nDeine bisherigen Spielstände liegen in user/%s.", "\n\nI salvataggi precedenti sono in user/%s.",
                "\n\nSeus jogos salvos anteriores estão em user/%s.", "\n\n以前のセーブデータは user/%s にあります。",
                "\n\n이전 저장 데이터는 user/%s 에 있습니다.", "\n\n你之前的存档在 user/%s。", "\n\n你之前的存檔在 user/%s。");
        put("Saves imported", "Sauvegardes importées", "Spielstände importiert", "Salvataggi importati",
                "Jogos salvos importados", "セーブデータをインポートしました", "저장 데이터를 가져왔습니다", "存档已导入",
                "存檔已匯入");
        put("\n\nPC saves were automatically converted to Switch format.",
                "\n\nLes sauvegardes PC ont été automatiquement converties au format Switch.",
                "\n\nPC-Spielstände wurden automatisch in das Switch-Format konvertiert.",
                "\n\nI salvataggi PC sono stati convertiti automaticamente nel formato Switch.",
                "\n\nOs jogos salvos do PC foram convertidos automaticamente para o formato do Switch.",
                "\n\nPC のセーブデータが自動的に Switch 形式に変換されました。",
                "\n\nPC 저장 데이터가 Switch 형식으로 자동 변환되었습니다.",
                "\n\nPC 存档已自动转换为 Switch 格式。",
                "\n\nPC 存檔已自動轉換為 Switch 格式。");
        put("%d files (%s). The game loads them at its next start.",
                "%d fichiers (%s). Le jeu les charge à son prochain démarrage.",
                "%d Dateien (%s). Das Spiel lädt sie beim nächsten Start.",
                "%d file (%s). Il gioco li carica al prossimo avvio.",
                "%d arquivos (%s). O jogo os carrega na próxima vez que iniciar.",
                "%d 個のファイル（%s）。次回の起動時にゲームが読み込みます。",
                "파일 %d개 (%s). 다음 실행 때 게임이 불러옵니다.",
                "%d 个文件（%s）。游戏下次启动时会读取。",
                "%d 個檔案（%s）。遊戲下次啟動時會讀取。");
        put("Import failed", "Échec de l'importation", "Import fehlgeschlagen", "Importazione non riuscita",
                "Falha na importação", "インポートできませんでした", "가져오기 실패", "导入失败", "匯入失敗");
        put("No saves", "Aucune sauvegarde", "Keine Spielstände", "Nessun salvataggio", "Nenhum jogo salvo",
                "セーブデータなし", "저장 데이터 없음", "没有存档", "沒有存檔");
        put("There are no saves yet.", "Il n'y a pas encore de sauvegarde.", "Es gibt noch keine Spielstände.",
                "Non ci sono ancora salvataggi.", "Ainda não há jogos salvos.", "まだセーブデータがありません。",
                "아직 저장 데이터가 없습니다.", "还没有存档。", "還沒有存檔。");
        put("Saves exported", "Sauvegardes exportées", "Spielstände exportiert", "Salvataggi esportati",
                "Jogos salvos exportados", "セーブデータをエクスポートしました", "저장 데이터를 내보냈습니다", "存档已导出",
                "存檔已匯出");
        put("Saved to Download/%s. The Import button takes it back as is.",
                "Enregistré dans Download/%s. Le bouton Importer le reprend tel quel.",
                "Gespeichert in Download/%s. Die Importieren-Taste übernimmt die Datei unverändert.",
                "Salvato in Download/%s. Il pulsante Importa lo riprende così com'è.",
                "Salvo em Download/%s. O botão Importar o aceita como está.",
                "Download/%s に保存しました。インポートボタンでそのまま読み込めます。",
                "Download/%s 에 저장했습니다. 가져오기 버튼으로 그대로 불러올 수 있습니다.",
                "已保存到 Download/%s。可用“导入”按钮原样导入。",
                "已儲存到 Download/%s。可用「匯入」按鈕原樣匯入。");
        put("Export failed", "Échec de l'exportation", "Export fehlgeschlagen", "Esportazione non riuscita",
                "Falha na exportação", "エクスポートできませんでした", "내보내기 실패", "导出失败", "匯出失敗");
        // Mods
        put("Not a mod", "Ce n'est pas un mod", "Kein Mod", "Non è una mod", "Não é um mod", "MOD ではありません",
                "모드가 아닙니다", "不是模组", "不是模組");
        put("Choose a mod's ZIP file (with a romfs folder inside) or a .cpk file that replaces one of the game's.",
                "Choisissez le fichier ZIP d'un mod (avec un dossier romfs dedans) ou un fichier .cpk qui remplace un de ceux du jeu.",
                "Wähle die ZIP-Datei eines Mods (mit einem romfs-Ordner darin) oder eine .cpk-Datei, die eine des Spiels ersetzt.",
                "Scegli il file ZIP di una mod (con una cartella romfs dentro) o un file .cpk che sostituisce uno di quelli del gioco.",
                "Escolha o arquivo ZIP de um mod (com uma pasta romfs dentro) ou um arquivo .cpk que substitua um dos do jogo.",
                "MOD の ZIP ファイル（中に romfs フォルダがあるもの）か、ゲームのファイルを置き換える .cpk ファイルを選んでください。",
                "모드의 ZIP 파일(안에 romfs 폴더가 있는 것) 또는 게임 파일 하나를 대체하는 .cpk 파일을 선택하세요.",
                "请选择模组的 ZIP 文件（内含 romfs 文件夹），或替换游戏文件的 .cpk 文件。",
                "請選擇模組的 ZIP 檔案（內含 romfs 資料夾），或替換遊戲檔案的 .cpk 檔案。");
        put("Installing the mod…", "Installation du mod…", "Mod wird installiert…", "Installazione della mod…",
                "Instalando o mod…", "MOD をインストール中…", "모드 설치 중…", "正在安装模组…", "正在安裝模組…");
        put("Install failed", "Échec de l'installation", "Installation fehlgeschlagen", "Installazione non riuscita",
                "Falha na instalação", "インストールできませんでした", "설치 실패", "安装失败", "安裝失敗");
        put("That ZIP has no romfs folder. A mod holds the files it replaces under romfs/, with the same paths as the game's.",
                "Ce ZIP n'a pas de dossier romfs. Un mod contient les fichiers qu'il remplace sous romfs/, avec les mêmes chemins que ceux du jeu.",
                "Diese ZIP-Datei hat keinen romfs-Ordner. Ein Mod enthält die Dateien, die er ersetzt, unter romfs/, mit denselben Pfaden wie im Spiel.",
                "Quello ZIP non ha una cartella romfs. Una mod contiene i file che sostituisce in romfs/, con gli stessi percorsi di quelli del gioco.",
                "Esse ZIP não tem uma pasta romfs. Um mod traz os arquivos que substitui em romfs/, com os mesmos caminhos que os do jogo.",
                "その ZIP には romfs フォルダがありません。MOD は置き換えるファイルを、ゲームと同じパスで romfs/ の下に持っています。",
                "그 ZIP에는 romfs 폴더가 없습니다. 모드는 대체할 파일을 게임과 같은 경로로 romfs/ 아래에 담고 있습니다.",
                "该 ZIP 没有 romfs 文件夹。模组应把要替换的文件放在 romfs/ 下，路径与游戏文件相同。",
                "該 ZIP 沒有 romfs 資料夾。模組應把要替換的檔案放在 romfs/ 下，路徑與遊戲檔案相同。");
        put("Mod installed", "Mod installé", "Mod installiert", "Mod installata", "Mod instalado", "MOD をインストールしました",
                "모드를 설치했습니다", "模组已安装", "模組已安裝");
        put("%d files in mods/%s. The game loads it at its next start.",
                "%d fichiers dans mods/%s. Le jeu le charge à son prochain démarrage.",
                "%d Dateien in mods/%s. Das Spiel lädt ihn beim nächsten Start.",
                "%d file in mods/%s. Il gioco la carica al prossimo avvio.",
                "%d arquivos em mods/%s. O jogo o carrega na próxima vez que iniciar.",
                "%d 個のファイルを mods/%s に入れました。次回の起動時にゲームが読み込みます。",
                "파일 %d개를 mods/%s 에 넣었습니다. 다음 실행 때 게임이 불러옵니다.",
                "%d 个文件已放入 mods/%s。游戏下次启动时会加载。",
                "%d 個檔案已放入 mods/%s。遊戲下次啟動時會載入。");
        put("No mods", "Aucun mod", "Keine Mods", "Nessuna mod", "Nenhum mod", "MOD がありません", "모드 없음", "没有模组",
                "沒有模組");
        put("No mods yet. Install a ZIP or a .cpk, or copy each mod to Internal storage/%s/mods/<name>/romfs/ (the same paths as the game's files).",
                "Pas encore de mod. Installez un ZIP ou un .cpk, ou copiez chaque mod dans Stockage interne/%s/mods/<nom>/romfs/ (avec les mêmes chemins que les fichiers du jeu).",
                "Noch keine Mods. Installiere eine ZIP- oder .cpk-Datei oder kopiere jeden Mod nach Interner Speicher/%s/mods/<Name>/romfs/ (mit denselben Pfaden wie die Dateien des Spiels).",
                "Ancora nessuna mod. Installa uno ZIP o un .cpk, oppure copia ogni mod in Memoria interna/%s/mods/<nome>/romfs/ (con gli stessi percorsi dei file del gioco).",
                "Ainda não há mods. Instale um ZIP ou um .cpk, ou copie cada mod para Armazenamento interno/%s/mods/<nome>/romfs/ (com os mesmos caminhos que os arquivos do jogo).",
                "まだ MOD がありません。ZIP か .cpk をインストールするか、各 MOD を 内部ストレージ/%s/mods/<名前>/romfs/ にコピーしてください（ゲームのファイルと同じパスで）。",
                "아직 모드가 없습니다. ZIP이나 .cpk를 설치하거나, 각 모드를 내부 저장소/%s/mods/<이름>/romfs/ 에 복사하세요 (게임 파일과 같은 경로로).",
                "还没有模组。请安装 ZIP 或 .cpk，或把每个模组复制到 内部存储/%s/mods/<名称>/romfs/（路径与游戏文件相同）。",
                "還沒有模組。請安裝 ZIP 或 .cpk，或把每個模組複製到 內部儲存空間/%s/mods/<名稱>/romfs/（路徑與遊戲檔案相同）。");
        put("Active mods", "Mods actifs", "Aktive Mods", "Mod attive", "Mods ativos", "有効な MOD", "활성 모드", "启用的模组",
                "啟用的模組");
        put("Apply", "Appliquer", "Übernehmen", "Applica", "Aplicar", "適用", "적용", "应用", "套用");
        put("A mod folder could not be renamed: %s", "Impossible de renommer le dossier d'un mod : %s",
                "Ein Mod-Ordner konnte nicht umbenannt werden: %s", "Impossibile rinominare la cartella di una mod: %s",
                "Não foi possível renomear a pasta de um mod: %s", "MOD フォルダの名前を変更できませんでした：%s",
                "모드 폴더 이름을 바꿀 수 없습니다: %s", "无法重命名模组文件夹：%s", "無法重新命名模組資料夾：%s");
        // Logs
        put("Exporting...", "Exportation...", "Wird exportiert...", "Esportazione...", "Exportando...", "エクスポート中...", "내보내는 중...", "正在导出...", "正在匯出...");
        put("Logs exported to Download/%s", "Journaux exportés dans Download/%s", "Protokolle nach Download/%s exportiert",
                "Log esportati in Download/%s", "Registros exportados para Download/%s",
                "ログを Download/%s に書き出しました", "로그를 Download/%s 에 내보냈습니다", "日志已导出到 Download/%s",
                "記錄已匯出到 Download/%s");
        put("Share logs", "Partager les journaux", "Protokolle teilen", "Condividi i log", "Compartilhar registros",
                "ログを共有", "로그 공유", "分享日志", "分享記錄");
        put("Could not export the logs: %s", "Impossible d'exporter les journaux : %s",
                "Protokolle konnten nicht exportiert werden: %s", "Impossibile esportare i log: %s",
                "Não foi possível exportar os registros: %s", "ログを書き出せませんでした：%s",
                "로그를 내보낼 수 없습니다: %s", "无法导出日志：%s", "無法匯出記錄：%s");
        // Performance options
        put("Copies on several cores", "Copies sur plusieurs cœurs", "Kopieren auf mehreren Kernen", "Copie su più core",
                "Cópias em vários núcleos", "複数コアでコピー", "여러 코어로 복사", "多核复制", "多核心複製");
        put("Automatic", "Automatique", "Automatisch", "Automatico",
                "Automático", "自動", "자동", "自动", "自動");
        put("1 more core", "1 cœur de plus", "1 weiterer Kern", "1 core in più",
                "Mais 1 núcleo", "1コア追加", "코어 1개 추가", "增加 1 个核心", "增加 1 個核心");
        put("2 more cores", "2 cœurs de plus", "2 weitere Kerne", "2 core in più",
                "Mais 2 núcleos", "2コア追加", "코어 2개 추가", "增加 2 个核心", "增加 2 個核心");
        put("3 more cores", "3 cœurs de plus", "3 weitere Kerne", "3 core in più",
                "Mais 3 núcleos", "3コア追加", "코어 3개 추가", "增加 3 个核心", "增加 3 個核心");
        put("Drawing on its own thread (experimental)", "Rendu dans un thread séparé (expérimental)", "Zeichnen in eigenem Thread (experimentell)", "Disegno in un thread separato (sperimentale)",
                "Desenho em thread própria (experimental)", "描画を別スレッドで実行（実験的）", "별도 스레드에서 그리기 (실험적)", "在独立线程中绘制（实验性）", "在獨立執行緒中繪製（實驗性）");
        put("GPU hang diagnosis", "Diagnostic des blocages du GPU", "Diagnose von GPU-Hängern", "Diagnosi dei blocchi della GPU",
                "Diagnóstico de travamentos da GPU", "GPU停止の診断", "GPU 멈춤 진단", "GPU 卡死诊断", "GPU 當機診斷");
        put("Show frames in step with the screen (experimental)", "Afficher les images au rythme de l'écran (expérimental)", "Bilder im Takt des Bildschirms zeigen (experimentell)",
                "Mostra i fotogrammi al ritmo dello schermo (sperimentale)", "Mostrar os quadros no ritmo da tela (experimental)", "画面の更新に合わせてフレームを表示（実験的）",
                "화면 주기에 맞춰 프레임 표시 (실험적)", "按屏幕节奏显示画面（实验性）", "依螢幕節奏顯示畫面（實驗性）");
        put("Off (each frame as soon as it is ready)", "Désactivé (chaque image dès qu'elle est prête)", "Aus (jedes Bild, sobald es fertig ist)", "Disattivato (ogni fotogramma appena è pronto)",
                "Desativado (cada quadro assim que fica pronto)", "オフ（完成したフレームをすぐ表示）", "끔 (완성되는 즉시 표시)", "关（画面完成后立即显示）", "關（畫面完成後立即顯示）");
        put("On (more even motion; slightly more input delay)", "Activé (mouvement plus régulier ; commandes un peu moins réactives)", "An (gleichmäßigere Bewegung; etwas mehr Eingabeverzögerung)",
                "Attivato (movimento più regolare; comandi leggermente meno pronti)", "Ativado (movimento mais uniforme; um pouco mais de atraso nos controles)", "オン（動きがより均一。操作の遅延が少し増える）",
                "켬 (더 고른 움직임, 입력 지연이 조금 늘어남)", "开（动作更均匀；操作延迟略增）", "開（動作更均勻；操作延遲略增）");
        put("Less waiting on the GPU (experimental)", "Moins d'attente sur le GPU (expérimental)", "Weniger Warten auf der GPU (experimentell)",
                "Meno attese sulla GPU (sperimentale)", "Menos espera na GPU (experimental)", "GPUの待ち時間を減らす（実験的）",
                "GPU 대기 줄이기 (실험적)", "减少 GPU 等待（实验性）", "減少 GPU 等待（實驗性）");
        put("On (may raise the frame rate; turn it off if you see flicker or black bands)", "Activé (peut donner plus d'images par seconde ; à désactiver en cas de scintillement ou de bandes noires)", "An (kann die Bildrate erhöhen; bei Flackern oder schwarzen Streifen ausschalten)",
                "Attivato (può aumentare i fotogrammi al secondo; disattivalo se vedi sfarfallii o bande nere)", "Ativado (pode aumentar os quadros por segundo; desative se vir cintilação ou faixas pretas)", "オン（フレームレートが上がることがあります。ちらつきや黒い帯が出たらオフに）",
                "켬 (프레임이 오를 수 있음, 깜빡임이나 검은 띠가 보이면 끄세요)", "开（可能提高帧率；若出现闪烁或黑带请关闭）", "開（可能提高影格率；若出現閃爍或黑帶請關閉）");
        put("Pause the game while the screen is off or another app is open", "Mettre le jeu en pause quand l'écran est éteint ou qu'une autre appli est ouverte", "Spiel anhalten, wenn der Bildschirm aus oder eine andere App offen ist",
                "Metti in pausa il gioco a schermo spento o con un'altra app aperta", "Pausar o jogo com a tela desligada ou outro app aberto", "画面オフ中や他のアプリの使用中はゲームを一時停止",
                "화면이 꺼지거나 다른 앱을 열면 게임 일시 정지", "屏幕关闭或打开其他应用时暂停游戏", "螢幕關閉或開啟其他應用程式時暫停遊戲");
        put("On (smoother when you come back)", "Activé (reprise plus fluide)", "An (läuft nach der Rückkehr flüssiger)",
                "Attivato (più fluido al ritorno)", "Ativado (mais fluido ao voltar)", "オン（戻ったときの動きがなめらか）",
                "켬 (돌아왔을 때 더 부드러움)", "开（返回后更流畅）", "開（返回後更流暢）");
        put("Off (the game goes on in the background)", "Désactivé (le jeu continue en arrière-plan)", "Aus (das Spiel läuft im Hintergrund weiter)",
                "Disattivato (il gioco continua in background)", "Desativado (o jogo continua em segundo plano)", "オフ（バックグラウンドでも進む）",
                "끔 (백그라운드에서 계속 실행)", "关（游戏在后台继续运行）", "關（遊戲在背景繼續執行）");
        put("Draw less when hidden objects appear (experimental)", "Dessiner moins quand des objets cachés apparaissent (expérimental)", "Weniger zeichnen, wenn verdeckte Objekte auftauchen (experimentell)",
                "Disegna meno quando appaiono oggetti nascosti (sperimentale)", "Desenhar menos quando objetos ocultos aparecem (experimental)", "隠れた物が現れたときの描画を減らす（実験的）",
                "가려진 물체가 나타날 때 덜 그리기 (실험적)", "隐藏物体出现时减少绘制（实验性）", "隱藏物體出現時減少繪製（實驗性）");
        put("Off (everything is drawn for a moment)", "Désactivé (tout est dessiné un instant)", "Aus (kurz wird alles gezeichnet)", "Disattivato (per un attimo si disegna tutto)",
                "Desativado (tudo é desenhado por um instante)", "オフ（一瞬すべてを描画）", "끔 (잠시 모두 그림)", "关（短暂绘制全部）", "關（短暫繪製全部）");
        put("On (fewer dips while running; things may show a little later)", "Activé (moins de ralentissements en courant ; des objets peuvent apparaître un peu plus tard)",
                "An (weniger Einbrüche beim Laufen; manches erscheint etwas später)", "Attivato (meno cali mentre corri; qualcosa può apparire un po' più tardi)",
                "Ativado (menos quedas ao correr; algo pode aparecer um pouco mais tarde)", "オン（走行中の低下が減る。物が少し遅れて見えることがある）",
                "켬 (달릴 때 끊김 감소, 물체가 조금 늦게 보일 수 있음)", "开（奔跑时掉帧更少；物体可能稍晚出现）", "開（奔跑時掉幀更少；物體可能稍晚出現）");
        put("Off (normal)", "Désactivé (normal)", "Aus (normal)", "Disattivato (normale)", "Desativado (normal)", "オフ（標準）", "끔 (기본)", "关（默认）", "關（預設）");
        put("Reduced (to report a freeze)", "Réduit (pour signaler un blocage)", "Reduziert (um einen Hänger zu melden)", "Ridotta (per segnalare un blocco)",
                "Reduzido (para relatar um travamento)", "簡易（フリーズの報告用）", "간단히 (멈춤 현상 보고용)", "精简（用于报告卡死）", "精簡（用於回報當機）");
        put("Detailed (more exact, slower)", "Détaillé (plus précis, plus lent)", "Ausführlich (genauer, langsamer)", "Dettagliata (più precisa, più lenta)",
                "Detalhado (mais preciso, mais lento)", "詳細（より正確、低速）", "자세히 (더 정확함, 더 느림)", "详细（更精确，更慢）", "詳細（更精確，更慢）");
        put("GPU at full clock", "GPU à fréquence maximale", "GPU mit vollem Takt", "GPU alla massima frequenza",
                "GPU na frequência máxima", "GPUを最大クロックで動作", "GPU 최대 클럭", "GPU 最高频率", "GPU 最高頻率");
        put("On (more heat and battery use)", "Activé (plus de chaleur et de batterie)", "An (mehr Wärme und Akkuverbrauch)", "Attivato (più calore e consumo)",
                "Ativado (mais calor e consumo de bateria)", "オン（発熱と電池消費が増加）", "켬 (발열과 배터리 소모 증가)", "开（发热和耗电增加）", "開（發熱和耗電增加）");
        // The controls editor
        put("Drag the controls where you want them.\nThe d-pad and A B X Y move together. Red: they touch.",
                "Faites glisser les commandes où vous voulez.\nLa croix et A B X Y bougent ensemble. En rouge : elles se touchent.",
                "Ziehe die Tasten an die gewünschte Stelle.\nSteuerkreuz und A B X Y bewegen sich gemeinsam. Rot: sie berühren sich.",
                "Trascina i comandi dove vuoi.\nLa croce direzionale e A B X Y si muovono insieme. In rosso: si toccano.",
                "Arraste os controles para onde quiser.\nO direcional e A B X Y se movem juntos. Em vermelho: estão se tocando.",
                "操作ボタンを好きな位置へドラッグしてください。\n十字ボタンと A B X Y は一緒に動きます。赤：重なっています。",
                "컨트롤을 원하는 곳으로 끌어 놓으세요.\n방향 버튼과 A B X Y는 함께 움직입니다. 빨간색: 서로 닿음.",
                "把按键拖到你想要的位置。\n十字键和 A B X Y 会一起移动。红色：互相重叠。",
                "把按鍵拖到你想要的位置。\n十字鍵和 A B X Y 會一起移動。紅色：互相重疊。");
        put("Reset", "Réinitialiser", "Zurücksetzen", "Ripristina", "Restaurar", "リセット", "초기화", "重置", "重設");
        put("Save", "Enregistrer", "Speichern", "Salva", "Salvar", "保存", "저장", "保存", "儲存");
        put("Controls saved", "Commandes enregistrées", "Steuerung gespeichert", "Comandi salvati", "Controles salvos",
                "保存しました", "저장했습니다", "已保存", "已儲存");
        put("Could not write config.txt", "Impossible d'écrire config.txt", "config.txt konnte nicht geschrieben werden",
                "Impossibile scrivere config.txt", "Não foi possível gravar config.txt", "config.txt を書き込めませんでした",
                "config.txt 를 쓸 수 없습니다", "无法写入 config.txt", "無法寫入 config.txt");
        // The SD card
        put("Game's location: SD card (experimental)", "Emplacement du jeu : carte SD (expérimental)", "Speicherort des Spiels: SD-Karte (experimentell)", "Posizione del gioco: scheda SD (sperimentale)", "Local do jogo: cartão SD (experimental)", "ゲームの保存先：SDカード（実験的）", "게임 위치: SD 카드 (실험적)", "游戏位置：SD 卡（实验性）", "遊戲位置：SD 卡（實驗性）");
        put("Game's location: internal storage", "Emplacement du jeu : stockage interne", "Speicherort des Spiels: interner Speicher", "Posizione del gioco: memoria interna", "Local do jogo: armazenamento interno", "ゲームの保存先：内部ストレージ", "게임 위치: 내부 저장소", "游戏位置：内部存储", "遊戲位置：內部儲存空間");
        put("Change", "Changer", "Ändern", "Cambia", "Alterar", "変更", "변경", "更改", "變更");
        put("Copy not in use: internal storage", "Copie non utilisée : stockage interne", "Nicht benutzte Kopie: interner Speicher", "Copia non in uso: memoria interna", "Cópia sem uso: armazenamento interno", "未使用のコピー：内部ストレージ", "사용하지 않는 사본: 내부 저장소", "未使用的副本：内部存储", "未使用的副本：內部儲存空間");
        put("Copy not in use: SD card", "Copie non utilisée : carte SD", "Nicht benutzte Kopie: SD-Karte", "Copia non in uso: scheda SD", "Cópia sem uso: cartão SD", "未使用のコピー：SDカード", "사용하지 않는 사본: SD 카드", "未使用的副本：SD 卡", "未使用的副本：SD 卡");
        put("Delete from internal storage", "Supprimer du stockage interne", "Aus dem internen Speicher löschen", "Elimina dalla memoria interna", "Excluir do armazenamento interno", "内部ストレージから削除", "내부 저장소에서 삭제", "从内部存储中删除", "從內部儲存空間刪除");
        put("Delete from SD card", "Supprimer de la carte SD", "Von der SD-Karte löschen", "Elimina dalla scheda SD", "Excluir do cartão SD", "SDカードから削除", "SD 카드에서 삭제", "从 SD 卡中删除", "從 SD 卡刪除");
        put("The game is still running. Close it before you delete the copy.", "Le jeu est encore ouvert. Fermez-le avant de supprimer la copie.", "Das Spiel läuft noch. Beende es, bevor du die Kopie löschst.", "Il gioco è ancora aperto. Chiudilo prima di eliminare la copia.", "O jogo ainda está aberto. Feche-o antes de excluir a cópia.", "ゲームがまだ動いています。コピーを削除する前に終了してください。", "게임이 아직 실행 중입니다. 사본을 삭제하기 전에 종료하세요.", "游戏仍在运行。请先关闭游戏，再删除副本。", "遊戲仍在執行。請先關閉遊戲，再刪除副本。");
        put("This app plays from the SD card. The copy on internal storage is deleted, which frees about 11 GB. Do it once you have played from the card for a while and everything is fine. Saves and settings are not touched.", "Cette application joue depuis la carte SD. La copie du stockage interne sera supprimée, ce qui libère environ 11 Go. Faites-le après avoir joué un moment depuis la carte, si tout va bien. Les sauvegardes et les réglages ne sont pas touchés.", "Diese App spielt von der SD-Karte. Die Kopie im internen Speicher wird gelöscht, das macht etwa 11 GB frei. Mach es erst, wenn du eine Weile von der Karte gespielt hast und alles gut läuft. Spielstände und Einstellungen bleiben unberührt.", "Questa app gioca dalla scheda SD. La copia nella memoria interna viene eliminata, liberando circa 11 GB. Fallo dopo aver giocato per un po' dalla scheda, se va tutto bene. Salvataggi e impostazioni non vengono toccati.", "Este app joga a partir do cartão SD. A cópia do armazenamento interno será excluída, o que libera cerca de 11 GB. Faça depois de jogar um tempo a partir do cartão, se estiver tudo bem. Os jogos salvos e os ajustes não são alterados.", "このアプリはSDカードからプレイしています。内部ストレージのコピーを削除し、約11 GBを空けます。カードでしばらくプレイし、問題がないことを確かめてから実行してください。セーブデータと設定はそのままです。", "이 앱은 SD 카드에서 플레이합니다. 내부 저장소의 사본이 삭제되어 약 11GB가 확보됩니다. 카드로 한동안 플레이해 보고 문제가 없을 때 하세요. 저장 데이터와 설정은 그대로입니다.", "此应用从 SD 卡运行游戏。内部存储中的副本将被删除，可释放约 11 GB。请先从卡上玩一段时间，确认一切正常后再执行。存档和设置不受影响。", "此應用程式從 SD 卡執行遊戲。內部儲存空間中的副本將被刪除，可釋放約 11 GB。請先從卡上玩一段時間，確認一切正常後再執行。存檔和設定不受影響。");
        put("This app plays from internal storage. The copy on the SD card is deleted, which frees about 11 GB. If you want to play from the card, cancel and choose it with \"Change\" first. Saves and settings are not touched.", "Cette application joue depuis le stockage interne. La copie de la carte SD sera supprimée, ce qui libère environ 11 Go. Si vous voulez jouer depuis la carte, annulez et choisissez-la d'abord avec « Changer ». Les sauvegardes et les réglages ne sont pas touchés.", "Diese App spielt vom internen Speicher. Die Kopie auf der SD-Karte wird gelöscht, das macht etwa 11 GB frei. Wenn du von der Karte spielen willst, brich ab und wähle sie zuerst mit „Ändern“. Spielstände und Einstellungen bleiben unberührt.", "Questa app gioca dalla memoria interna. La copia sulla scheda SD viene eliminata, liberando circa 11 GB. Se vuoi giocare dalla scheda, annulla e sceglila prima con «Cambia». Salvataggi e impostazioni non vengono toccati.", "Este app joga a partir do armazenamento interno. A cópia do cartão SD será excluída, o que libera cerca de 11 GB. Se quiser jogar a partir do cartão, cancele e escolha-o antes com “Alterar”. Os jogos salvos e os ajustes não são alterados.", "このアプリは内部ストレージからプレイしています。SDカードのコピーを削除し、約11 GBを空けます。カードからプレイしたい場合は、キャンセルして先に「変更」でカードを選んでください。セーブデータと設定はそのままです。", "이 앱은 내부 저장소에서 플레이합니다. SD 카드의 사본이 삭제되어 약 11GB가 확보됩니다. 카드로 플레이하려면 취소하고 먼저 '변경'에서 카드를 선택하세요. 저장 데이터와 설정은 그대로입니다.", "此应用从内部存储运行游戏。SD 卡上的副本将被删除，可释放约 11 GB。如果想从卡上玩，请取消，并先用“更改”选择 SD 卡。存档和设置不受影响。", "此應用程式從內部儲存空間執行遊戲。SD 卡上的副本將被刪除，可釋放約 11 GB。如果想從卡上玩，請取消，並先用「變更」選擇 SD 卡。存檔和設定不受影響。");
        put("\"%s\" is installed too. If it plays from the SD card, it will no longer find the game there.", "« %s » est aussi installée. Si elle joue depuis la carte SD, elle n'y trouvera plus le jeu.", "„%s“ ist auch installiert. Wenn sie von der SD-Karte spielt, findet sie das Spiel dort nicht mehr.", "Anche «%s» è installata. Se gioca dalla scheda SD, non troverà più il gioco lì.", "“%s” também está instalado. Se ele joga a partir do cartão SD, não encontrará mais o jogo lá.", "「%s」もインストールされています。SDカードからプレイしている場合、そこにゲームが見つからなくなります。", "'%s'도 설치되어 있습니다. SD 카드에서 플레이하는 경우 더 이상 거기에서 게임을 찾을 수 없습니다.", "“%s”也已安装。如果它从 SD 卡运行游戏，将无法再在那里找到游戏。", "「%s」也已安裝。如果它從 SD 卡執行遊戲，將無法再在那裡找到遊戲。");
        put("Delete", "Supprimer", "Löschen", "Elimina", "Excluir", "削除", "삭제", "删除", "刪除");
        put("Where the game's files are", "Où se trouvent les fichiers du jeu", "Wo die Spieldateien liegen", "Dove sono i file del gioco", "Onde ficam os arquivos do jogo", "ゲームファイルの場所", "게임 파일의 위치", "游戏文件的位置", "遊戲檔案的位置");
        put("No SD card was found.", "Aucune carte SD trouvée.", "Keine SD-Karte gefunden.", "Nessuna scheda SD trovata.", "Nenhum cartão SD encontrado.", "SDカードが見つかりません。", "SD 카드를 찾을 수 없습니다.", "未找到 SD 卡。", "找不到 SD 卡。");
        put("Copy the game's files (about 11 GB) from the SD card to internal storage and play from there. Those on the card are not deleted.", "Copier les fichiers du jeu (environ 11 Go) de la carte SD vers le stockage interne et jouer depuis celui-ci. Ceux de la carte ne sont pas supprimés.", "Die Spieldateien (etwa 11 GB) von der SD-Karte in den internen Speicher kopieren und von dort spielen. Die auf der Karte werden nicht gelöscht.", "Copia i file del gioco (circa 11 GB) dalla scheda SD alla memoria interna e gioca da lì. Quelli sulla scheda non vengono eliminati.", "Copiar os arquivos do jogo (cerca de 11 GB) do cartão SD para o armazenamento interno e jogar a partir dele. Os do cartão não são excluídos.", "ゲームファイル（約11 GB）をSDカードから内部ストレージにコピーし、そこからプレイします。カード上のファイルは削除されません。", "게임 파일(약 11GB)을 SD 카드에서 내부 저장소로 복사하고 거기에서 플레이합니다. 카드에 있는 파일은 삭제되지 않습니다.", "将游戏文件（约 11 GB）从 SD 卡复制到内部存储，并从那里运行。卡上的文件不会被删除。", "將遊戲檔案（約 11 GB）從 SD 卡複製到內部儲存空間，並從那裡執行。卡上的檔案不會被刪除。");
        put("Use internal storage instead of the SD card.", "Utiliser le stockage interne au lieu de la carte SD.", "Den internen Speicher statt der SD-Karte verwenden.", "Usa la memoria interna invece della scheda SD.", "Usar o armazenamento interno em vez do cartão SD.", "SDカードの代わりに内部ストレージを使います。", "SD 카드 대신 내부 저장소를 사용합니다.", "使用内部存储而不是 SD 卡。", "使用內部儲存空間而不是 SD 卡。");
        put("Copy the game's files (about 11 GB) to the SD card and play from there. Those on internal storage are not deleted.", "Copier les fichiers du jeu (environ 11 Go) sur la carte SD et jouer depuis celle-ci. Ceux du stockage interne ne sont pas supprimés.", "Die Spieldateien (etwa 11 GB) auf die SD-Karte kopieren und von dort spielen. Die im internen Speicher werden nicht gelöscht.", "Copia i file del gioco (circa 11 GB) sulla scheda SD e gioca da lì. Quelli nella memoria interna non vengono eliminati.", "Copiar os arquivos do jogo (cerca de 11 GB) para o cartão SD e jogar a partir dele. Os do armazenamento interno não são excluídos.", "ゲームファイル（約11 GB）をSDカードにコピーし、そこからプレイします。内部ストレージのファイルは削除されません。", "게임 파일(약 11GB)을 SD 카드로 복사하고 거기에서 플레이합니다. 내부 저장소의 파일은 삭제되지 않습니다.", "将游戏文件（约 11 GB）复制到 SD 卡，并从那里运行。内部存储中的文件不会被删除。", "將遊戲檔案（約 11 GB）複製到 SD 卡，並從那裡執行。內部儲存空間中的檔案不會被刪除。");
        put("The SD card already has the game's files. Play from there.", "La carte SD contient déjà les fichiers du jeu. Jouer depuis celle-ci.", "Die SD-Karte hat die Spieldateien schon. Von dort spielen.", "La scheda SD ha già i file del gioco. Gioca da lì.", "O cartão SD já tem os arquivos do jogo. Jogar a partir dele.", "SDカードにはすでにゲームファイルがあります。そこからプレイします。", "SD 카드에 이미 게임 파일이 있습니다. 거기에서 플레이합니다.", "SD 卡中已有游戏文件，将从那里运行。", "SD 卡中已有遊戲檔案，將從那裡執行。");
        put("Prepare the game on the SD card (about 11 GB there, and around 1 GB on internal storage).", "Préparer le jeu sur la carte SD (environ 11 Go sur la carte et 1 Go dans le stockage interne).", "Das Spiel auf der SD-Karte vorbereiten (etwa 11 GB dort und rund 1 GB im internen Speicher).", "Prepara il gioco sulla scheda SD (circa 11 GB lì e circa 1 GB nella memoria interna).", "Preparar o jogo no cartão SD (cerca de 11 GB nele e 1 GB no armazenamento interno).", "SDカードにゲームを準備します（カードに約11 GB、内部ストレージに約1 GB）。", "SD 카드에 게임을 준비합니다(카드에 약 11GB, 내부 저장소에 약 1GB).", "在 SD 卡上准备游戏（卡上约 11 GB，内部存储约 1 GB）。", "在 SD 卡上準備遊戲（卡上約 11 GB，內部儲存空間約 1 GB）。");
        put("This is experimental. The game loads areas while you run: a slow card can cause stutter, long loading or objects that appear late. Do not take the card out while you play. Saves and settings stay on internal storage.", "C'est expérimental. Le jeu charge les zones pendant que vous courez : une carte lente peut provoquer des saccades, de longs chargements ou des objets qui apparaissent tard. Ne retirez pas la carte pendant que vous jouez. Les sauvegardes et les réglages restent dans le stockage interne.", "Das ist experimentell. Das Spiel lädt Gebiete, während du läufst: Eine langsame Karte kann zu Rucklern, langem Laden oder spät erscheinenden Objekten führen. Nimm die Karte beim Spielen nicht heraus. Spielstände und Einstellungen bleiben im internen Speicher.", "È sperimentale. Il gioco carica le zone mentre corri: una scheda lenta può causare scatti, caricamenti lunghi o oggetti che compaiono in ritardo. Non togliere la scheda mentre giochi. Salvataggi e impostazioni restano nella memoria interna.", "Isto é experimental. O jogo carrega áreas enquanto você corre: um cartão lento pode causar travadinhas, carregamentos longos ou objetos que aparecem tarde. Não retire o cartão enquanto joga. Os jogos salvos e os ajustes continuam no armazenamento interno.", "実験的な機能です。ゲームは移動中にエリアを読み込むため、遅いカードではカクつき、長いロード、オブジェクトの表示の遅れが起こることがあります。プレイ中はカードを抜かないでください。セーブデータと設定は内部ストレージに残ります。", "실험적 기능입니다. 게임은 이동하는 동안 지역을 불러오므로 느린 카드에서는 끊김, 긴 로딩, 늦게 나타나는 물체가 생길 수 있습니다. 플레이 중에는 카드를 빼지 마세요. 저장 데이터와 설정은 내부 저장소에 남습니다.", "这是实验性功能。游戏会在你奔跑时加载区域：较慢的卡可能导致卡顿、加载时间长或物体出现较晚。游戏时请勿取出卡。存档和设置保留在内部存储中。", "這是實驗性功能。遊戲會在你奔跑時載入區域：較慢的卡可能導致卡頓、載入時間長或物體較晚出現。遊戲時請勿取出卡。存檔和設定保留在內部儲存空間中。");
        put("On Android 10, uninstalling the app deletes the files on the card.", "Sous Android 10, désinstaller l'application supprime les fichiers de la carte.", "Unter Android 10 löscht das Deinstallieren der App die Dateien auf der Karte.", "Su Android 10, disinstallare l'app elimina i file sulla scheda.", "No Android 10, desinstalar o app exclui os arquivos do cartão.", "Android 10では、アプリをアンインストールするとカード上のファイルも削除されます。", "Android 10에서는 앱을 제거하면 카드의 파일도 삭제됩니다.", "在 Android 10 上，卸载应用会删除卡上的文件。", "在 Android 10 上，解除安裝應用程式會刪除卡上的檔案。");
        put("Copy", "Copier", "Kopieren", "Copia", "Copiar", "コピー", "복사", "复制", "複製");
        put("Use", "Utiliser", "Verwenden", "Usa", "Usar", "使う", "사용", "使用", "使用");
        put("Delete the copy on internal storage", "Supprimer la copie du stockage interne", "Die Kopie im internen Speicher löschen", "Elimina la copia nella memoria interna", "Excluir a cópia do armazenamento interno", "内部ストレージのコピーを削除", "내부 저장소의 사본 삭제", "删除内部存储中的副本", "刪除內部儲存空間中的副本");
        put("Delete the copy on the SD card", "Supprimer la copie de la carte SD", "Die Kopie auf der SD-Karte löschen", "Elimina la copia sulla scheda SD", "Excluir a cópia do cartão SD", "SDカードのコピーを削除", "SD 카드의 사본 삭제", "删除 SD 卡上的副本", "刪除 SD 卡上的副本");
        put("\"%s\" is installed too and plays from those files, so they are not deleted. If you no longer need it, uninstall it first. Your saves are not lost by that: they are in the folder %s.", "« %s » est aussi installée et utilise ces fichiers, ils ne sont donc pas supprimés. Si vous n'en avez plus besoin, désinstallez-la d'abord. Vos sauvegardes ne sont pas perdues : elles sont dans le dossier %s.", "„%s“ ist auch installiert und spielt mit diesen Dateien, deshalb werden sie nicht gelöscht. Wenn du die App nicht mehr brauchst, deinstalliere sie zuerst. Deine Spielstände gehen dabei nicht verloren: Sie liegen im Ordner %s.", "Anche «%s» è installata e usa quei file, quindi non vengono eliminati. Se non ti serve più, disinstallala prima. I salvataggi non vanno persi: sono nella cartella %s.", "“%s” também está instalado e usa esses arquivos, por isso eles não são excluídos. Se não precisar mais dele, desinstale-o antes. Seus jogos salvos não se perdem: estão na pasta %s.", "「%s」もインストールされていて、これらのファイルを使っているため削除しません。不要なら先にアンインストールしてください。セーブデータは失われません。フォルダー %s にあります。", "'%s'도 설치되어 있고 이 파일을 사용하므로 삭제하지 않습니다. 더 이상 필요 없으면 먼저 제거하세요. 저장 데이터는 사라지지 않으며 %s 폴더에 있습니다.", "“%s”也已安装并使用这些文件，因此不会删除。如果不再需要它，请先卸载。存档不会丢失：它们在文件夹 %s 中。", "「%s」也已安裝並使用這些檔案，因此不會刪除。如果不再需要它，請先解除安裝。存檔不會遺失：它們在資料夾 %s 中。");
        put("Not everything could be deleted: %s", "Tout n'a pas pu être supprimé : %s", "Es konnte nicht alles gelöscht werden: %s", "Non è stato possibile eliminare tutto: %s", "Não foi possível excluir tudo: %s", "一部を削除できませんでした：%s", "일부를 삭제하지 못했습니다: %s", "未能全部删除：%s", "未能全部刪除：%s");
        put("The SD card went away while you were playing, so the game was closed. What was not saved is lost.", "La carte SD a disparu pendant que vous jouiez, le jeu a donc été fermé. Ce qui n'était pas sauvegardé est perdu.", "Die SD-Karte war beim Spielen plötzlich weg, deshalb wurde das Spiel beendet. Nicht Gespeichertes ist verloren.", "La scheda SD è scomparsa mentre giocavi, quindi il gioco è stato chiuso. Ciò che non era salvato è perso.", "O cartão SD sumiu enquanto você jogava, por isso o jogo foi fechado. O que não estava salvo se perdeu.", "プレイ中にSDカードが認識されなくなったため、ゲームを終了しました。セーブしていない内容は失われました。", "플레이 중에 SD 카드 연결이 끊겨 게임을 종료했습니다. 저장하지 않은 내용은 사라졌습니다.", "游戏过程中 SD 卡断开，因此游戏已关闭。未保存的内容已丢失。", "遊戲過程中 SD 卡中斷連線，因此遊戲已關閉。未儲存的內容已遺失。");
        put("The SD card with the game's files was not found. Put it back in. Your saves are safe on internal storage.", "La carte SD contenant les fichiers du jeu est introuvable. Remettez-la. Vos sauvegardes sont en sécurité dans le stockage interne.", "Die SD-Karte mit den Spieldateien wurde nicht gefunden. Leg sie wieder ein. Deine Spielstände sind sicher im internen Speicher.", "La scheda SD con i file del gioco non è stata trovata. Reinseriscila. I tuoi salvataggi sono al sicuro nella memoria interna.", "O cartão SD com os arquivos do jogo não foi encontrado. Coloque-o de volta. Seus jogos salvos estão seguros no armazenamento interno.", "ゲームファイルの入ったSDカードが見つかりません。カードを入れ直してください。セーブデータは内部ストレージにあり、無事です。", "게임 파일이 있는 SD 카드를 찾을 수 없습니다. 다시 넣어 주세요. 저장 데이터는 내부 저장소에 안전하게 있습니다.", "未找到存有游戏文件的 SD 卡。请重新插入。你的存档安全地保存在内部存储中。", "找不到存有遊戲檔案的 SD 卡。請重新插入。你的存檔安全地保存在內部儲存空間中。");
        put("There is also a copy on internal storage: choose it with \"Change\".", "Il y a aussi une copie dans le stockage interne : choisissez-la avec « Changer ».", "Im internen Speicher liegt auch eine Kopie: Wähle sie mit „Ändern“.", "C'è anche una copia nella memoria interna: sceglila con «Cambia».", "Também há uma cópia no armazenamento interno: escolha-a com “Alterar”.", "内部ストレージにもコピーがあります。「変更」で選べます。", "내부 저장소에도 사본이 있습니다. '변경'에서 선택하세요.", "内部存储中也有一份副本：请用“更改”选择。", "內部儲存空間中也有一份副本：請用「變更」選擇。");
        put("The big files go to the SD card.", "Les gros fichiers vont sur la carte SD.", "Die großen Dateien kommen auf die SD-Karte.", "I file grandi vanno sulla scheda SD.", "Os arquivos grandes vão para o cartão SD.", "大きなファイルはSDカードに保存されます。", "큰 파일은 SD 카드에 저장됩니다.", "大文件会存到 SD 卡。", "大檔案會存到 SD 卡。");
        // Copying to the card and back
        put("Copying the game's files", "Copie des fichiers du jeu", "Spieldateien werden kopiert", "Copia dei file del gioco", "Copiando os arquivos do jogo", "ゲームファイルをコピー中", "게임 파일 복사 중", "正在复制游戏文件", "正在複製遊戲檔案");
        put("Keep the app open until it ends. It copies about 11 GB and then checks them, which can take a long time with a slow card. The files that are copied from stay where they are. If you stop it, it goes on from there the next time.", "Gardez l'application ouverte jusqu'à la fin. Elle copie environ 11 Go puis les vérifie, ce qui peut être long avec une carte lente. Les fichiers d'origine restent où ils sont. Si vous l'arrêtez, la copie reprendra au même endroit la prochaine fois.", "Lass die App offen, bis es fertig ist. Sie kopiert etwa 11 GB und prüft sie danach, was mit einer langsamen Karte lange dauern kann. Die ursprünglichen Dateien bleiben, wo sie sind. Wenn du abbrichst, geht es beim nächsten Mal dort weiter.", "Tieni l'app aperta fino alla fine. Copia circa 11 GB e poi li verifica, e con una scheda lenta può volerci molto. I file di origine restano dove sono. Se la interrompi, la prossima volta riprende da lì.", "Deixe o app aberto até terminar. Ele copia cerca de 11 GB e depois os verifica, o que pode demorar bastante com um cartão lento. Os arquivos de origem ficam onde estão. Se você parar, da próxima vez continua de onde parou.", "終わるまでアプリを開いたままにしてください。約11 GBをコピーしてから確認するため、遅いカードでは長くかかることがあります。コピー元のファイルはそのまま残ります。中止しても、次回は続きから再開します。", "끝날 때까지 앱을 열어 두세요. 약 11GB를 복사한 뒤 확인하므로 느린 카드에서는 오래 걸릴 수 있습니다. 원본 파일은 그대로 남습니다. 중지해도 다음에 이어서 진행합니다.", "完成前请保持应用打开。它会复制约 11 GB 并进行校验，较慢的卡可能需要很长时间。源文件保持不动。如果中途停止，下次会从停下的地方继续。", "完成前請保持應用程式開啟。它會複製約 11 GB 並進行檢查，較慢的卡可能需要很長時間。來源檔案保持不動。如果中途停止，下次會從停下的地方繼續。");
        put("Stop", "Arrêter", "Abbrechen", "Interrompi", "Parar", "中止", "중지", "停止", "停止");
        put("Stopped.", "Arrêté.", "Abgebrochen.", "Interrotto.", "Parado.", "中止しました。", "중지했습니다.", "已停止。", "已停止。");
        put("Not enough space: %.1f GB are needed and %.1f GB are free.", "Espace insuffisant : il faut %.1f Go et %.1f Go sont libres.", "Nicht genug Platz: %.1f GB werden gebraucht, %.1f GB sind frei.", "Spazio insufficiente: servono %.1f GB e ne sono liberi %.1f.", "Espaço insuficiente: são necessários %.1f GB e há %.1f GB livres.", "空き容量が足りません：%.1f GB必要ですが、空きは%.1f GBです。", "공간이 부족합니다: %.1fGB가 필요하지만 %.1fGB만 비어 있습니다.", "空间不足：需要 %.1f GB，可用 %.1f GB。", "空間不足：需要 %.1f GB，可用 %.1f GB。");
        put("%s did not read back as it was written, twice. The card may be damaged or fake.", "%s n'a pas été relu tel qu'il a été écrit, deux fois de suite. La carte est peut-être endommagée ou contrefaite.", "%s ließ sich zweimal nicht so lesen, wie es geschrieben wurde. Die Karte ist vielleicht defekt oder gefälscht.", "%s non è stato riletto com'era stato scritto, per due volte. La scheda potrebbe essere danneggiata o contraffatta.", "%s não foi lido de volta como foi gravado, duas vezes. O cartão pode estar danificado ou ser falso.", "%s を2回書き込みましたが、読み戻した内容が一致しませんでした。カードが破損しているか、偽物の可能性があります。", "%s 파일을 두 번 썼지만 다시 읽은 내용이 달랐습니다. 카드가 손상되었거나 가짜일 수 있습니다.", "%s 两次写入后读回的内容都不一致。卡可能已损坏或是假卡。", "%s 兩次寫入後讀回的內容都不一致。卡可能已損壞或是假卡。");
        put("It could not be copied: %s", "La copie a échoué : %s", "Kopieren fehlgeschlagen: %s", "Copia non riuscita: %s", "Não foi possível copiar: %s", "コピーできませんでした：%s", "복사하지 못했습니다: %s", "无法复制：%s", "無法複製：%s");
        put("Done: copied and checked.", "Terminé : copié et vérifié.", "Fertig: kopiert und geprüft.", "Fatto: copiato e verificato.", "Pronto: copiado e verificado.", "完了：コピーと確認が終わりました。", "완료: 복사하고 확인했습니다.", "完成：已复制并校验。", "完成：已複製並檢查。");
        put("Copying speed: %d MB/s.", "Vitesse de copie : %d Mo/s.", "Kopiergeschwindigkeit: %d MB/s.", "Velocità di copia: %d MB/s.", "Velocidade da cópia: %d MB/s.", "コピー速度：%d MB/秒。", "복사 속도: %dMB/s.", "复制速度：%d MB/s。", "複製速度：%d MB/s。");
        put("Copying (%d of %d MB)…", "Copie (%d sur %d Mo)…", "Kopieren (%d von %d MB)…", "Copia (%d di %d MB)…", "Copiando (%d de %d MB)…", "コピー中（%d / %d MB）…", "복사 중 (%d / %dMB)…", "正在复制（%d / %d MB）…", "正在複製（%d / %d MB）…");
        put("Checking (%d of %d MB)…", "Vérification (%d sur %d Mo)…", "Prüfen (%d von %d MB)…", "Verifica (%d di %d MB)…", "Verificando (%d de %d MB)…", "確認中（%d / %d MB）…", "확인 중 (%d / %dMB)…", "正在校验（%d / %d MB）…", "正在檢查（%d / %d MB）…");
        // Skipping the launcher, and the way back to it
        put("Skip this launcher", "Passer ce lanceur", "Diesen Launcher überspringen", "Salta questo launcher", "Pular este launcher", "このランチャーを省略", "이 런처 건너뛰기", "跳过此启动器", "略過此啟動器");
        put("From now on the app opens the game directly. To get back to the launcher, swipe in from the right edge.", "Désormais, l'application ouvre directement le jeu. Pour revenir au lanceur, balayez depuis le bord droit.", "Ab jetzt öffnet die App direkt das Spiel. Zurück zum Launcher: vom rechten Rand nach innen wischen.", "D'ora in poi l'app apre direttamente il gioco. Per tornare al launcher, scorri dal bordo destro.", "De agora em diante o app abre o jogo diretamente. Para voltar ao launcher, deslize a partir da borda direita.", "次回からアプリを開くとゲームが直接始まります。ランチャーに戻るには、右端からスワイプしてください。", "이제부터 앱을 열면 게임이 바로 시작됩니다. 런처로 돌아가려면 오른쪽 가장자리에서 안으로 미세요.", "从现在起，应用会直接打开游戏。要返回启动器，请从右边缘向内滑动。", "從現在起，應用程式會直接開啟遊戲。要返回啟動器，請從右邊緣向內滑動。");
        put("Open the launcher", "Ouvrir le lanceur", "Launcher öffnen", "Apri il launcher", "Abrir o launcher", "ランチャーを開く", "런처 열기", "打开启动器", "開啟啟動器");
        put("Saves, mods, the GPU driver, the game's files and the position of the controls are in the launcher.", "Les sauvegardes, les mods, le pilote GPU, les fichiers du jeu et la position des commandes sont dans le lanceur.", "Spielstände, Mods, der GPU-Treiber, die Spieldateien und die Position der Steuerung sind im Launcher.", "Salvataggi, mod, driver GPU, file del gioco e posizione dei comandi sono nel launcher.", "Os jogos salvos, os mods, o driver de GPU, os arquivos do jogo e a posição dos controles ficam no launcher.", "セーブデータ、Mod、GPUドライバー、ゲームファイル、操作ボタンの位置はランチャーにあります。", "저장 데이터, 모드, GPU 드라이버, 게임 파일, 조작 버튼 위치는 런처에 있습니다.", "存档、模组、GPU 驱动、游戏文件和按键位置都在启动器里。", "存檔、模組、GPU 驅動程式、遊戲檔案和按鍵位置都在啟動器裡。");
        put("Close the game and open the launcher", "Fermer le jeu et ouvrir le lanceur", "Spiel beenden und Launcher öffnen", "Chiudi il gioco e apri il launcher", "Fechar o jogo e abrir o launcher", "ゲームを終了してランチャーを開く", "게임을 종료하고 런처 열기", "关闭游戏并打开启动器", "關閉遊戲並開啟啟動器");
        put("What you have not saved is lost. Tap again to go on.", "Ce que vous n'avez pas sauvegardé sera perdu. Touchez à nouveau pour continuer.", "Nicht Gespeichertes geht verloren. Tippe noch einmal, um fortzufahren.", "Ciò che non hai salvato andrà perso. Tocca di nuovo per continuare.", "O que você não salvou será perdido. Toque de novo para continuar.", "セーブしていない内容は失われます。続けるにはもう一度タップしてください。", "저장하지 않은 내용은 사라집니다. 계속하려면 다시 누르세요.", "未保存的内容将丢失。再次点按以继续。", "未儲存的內容將遺失。再點一次以繼續。");
        // The main screen's minimap
        put("Main screen minimap", "Mini-carte de l'écran principal", "Minikarte auf dem Hauptbildschirm", "Minimappa dello schermo principale", "Minimapa da tela principal", "メイン画面のミニマップ", "메인 화면 미니맵", "主屏幕小地图", "主螢幕小地圖");
        put("Shown", "Affichée", "Sichtbar", "Visibile", "Visível", "表示", "표시", "显示", "顯示");
        put("Hidden (while the second screen shows it)", "Masquée (quand le second écran l'affiche)", "Ausgeblendet (solange der zweite Bildschirm sie zeigt)", "Nascosta (mentre la mostra il secondo schermo)", "Oculto (enquanto a segunda tela o mostra)", "非表示（2画面目に表示中）", "숨김 (보조 화면에 표시되는 동안)", "隐藏（第二屏幕显示地图时）", "隱藏（第二螢幕顯示地圖時）");
        put("The main screen's minimap is now hidden while the second screen shows the map. You can change that under \"Second screen\".", "La mini-carte de l'écran principal est désormais masquée quand le second écran affiche la carte. Vous pouvez changer cela dans « Second écran ».", "Die Minikarte auf dem Hauptbildschirm ist jetzt ausgeblendet, solange der zweite Bildschirm die Karte zeigt. Ändern kannst du das unter „Zweiter Bildschirm“.", "La minimappa dello schermo principale ora è nascosta mentre il secondo schermo mostra la mappa. Puoi cambiarlo in «Secondo schermo».", "O minimapa da tela principal agora fica oculto enquanto a segunda tela mostra o mapa. Você pode mudar isso em “Segunda tela”.", "2画面目にマップが表示されている間、メイン画面のミニマップは非表示になりました。「2画面目」で変更できます。", "보조 화면에 지도가 표시되는 동안 메인 화면의 미니맵이 이제 숨겨집니다. '보조 화면'에서 바꿀 수 있습니다.", "现在，第二屏幕显示地图时，主屏幕的小地图会隐藏。可在“第二屏幕”中更改。", "現在，第二螢幕顯示地圖時，主螢幕的小地圖會隱藏。可在「第二螢幕」中變更。");
        // The GPU driver
        put("Import driver", "Importer un pilote", "Treiber importieren", "Importa driver", "Importar driver", "ドライバーを読み込む", "드라이버 가져오기", "导入驱动", "匯入驅動程式");
        put("Remove", "Retirer", "Entfernen", "Rimuovi", "Remover", "外す", "제거", "移除", "移除");
        put("Download and install PurpleVK", "Télécharger et installer PurpleVK", "PurpleVK herunterladen und installieren", "Scarica e installa PurpleVK", "Baixar e instalar o PurpleVK", "PurpleVKをダウンロードしてインストール", "PurpleVK 다운로드 및 설치", "下载并安装 PurpleVK", "下載並安裝 PurpleVK");
        put("If this began when you installed a GPU driver, remove it under \"Game setup\".", "Si cela a commencé après l'installation d'un pilote GPU, retirez-le dans « Préparation du jeu ».", "Wenn das seit der Installation eines GPU-Treibers passiert, entferne ihn unter „Spiel einrichten“.", "Se succede da quando hai installato un driver GPU, rimuovilo in «Preparazione del gioco».", "Se isso começou quando você instalou um driver de GPU, remova-o em “Preparação do jogo”.", "GPUドライバーを入れてから起きるようになった場合は、「ゲームの準備」で外してください。", "GPU 드라이버를 설치한 뒤부터 생긴 문제라면 '게임 준비'에서 제거하세요.", "如果是在安装 GPU 驱动之后才出现的，请在“游戏准备”中移除该驱动。", "如果是在安裝 GPU 驅動程式之後才發生的，請在「遊戲準備」中移除該驅動程式。");
        put("PurpleVK is a free GPU driver, and the one the game was tested with most on your GPU (Adreno 740). With the system's driver, new graphics can stutter the first time they appear.", "PurpleVK est un pilote GPU gratuit, et celui avec lequel le jeu a été le plus testé sur votre GPU (Adreno 740). Avec le pilote du système, les nouveaux graphismes peuvent saccader à leur première apparition.", "PurpleVK ist ein kostenloser GPU-Treiber. Damit wurde das Spiel auf deiner GPU (Adreno 740) am meisten getestet. Mit dem Treiber des Systems kann es ruckeln, wenn neue Grafik zum ersten Mal erscheint.", "PurpleVK è un driver GPU gratuito, quello con cui il gioco è stato provato di più sulla tua GPU (Adreno 740). Con il driver di sistema la nuova grafica può scattare la prima volta che appare.", "O PurpleVK é um driver de GPU gratuito, e o jogo foi mais testado com ele na sua GPU (Adreno 740). Com o driver do sistema, gráficos novos podem engasgar na primeira vez que aparecem.", "PurpleVKは無料のGPUドライバーで、お使いのGPU（Adreno 740）ではこのドライバーで最も多くテストしました。システム標準のドライバーでは、新しい描画が初めて出るときにカクつくことがあります。", "PurpleVK는 무료 GPU 드라이버이며, 사용 중인 GPU(Adreno 740)에서 게임을 가장 많이 테스트한 드라이버입니다. 시스템 드라이버에서는 새로운 그래픽이 처음 나타날 때 끊길 수 있습니다.", "PurpleVK 是免费的 GPU 驱动，在你的 GPU（Adreno 740）上，游戏用它测试得最多。使用系统自带的驱动时，新画面首次出现可能会卡顿。", "PurpleVK 是免費的 GPU 驅動程式，在你的 GPU（Adreno 740）上，遊戲用它測試得最多。使用系統內建的驅動程式時，新畫面首次出現可能會卡頓。");
        put("PurpleVK is a free GPU driver, and the one the game was tested with most, but on an Adreno 740. It has not been tested on your GPU (Adreno %d) yet: the game may run better or worse.", "PurpleVK est un pilote GPU gratuit, et celui avec lequel le jeu a été le plus testé, mais sur un Adreno 740. Il n'a pas encore été testé sur votre GPU (Adreno %d) : le jeu peut tourner mieux ou moins bien.", "PurpleVK ist ein kostenloser GPU-Treiber. Damit wurde das Spiel am meisten getestet, aber auf einer Adreno 740. Auf deiner GPU (Adreno %d) wurde er noch nicht getestet: Das Spiel kann besser oder schlechter laufen.", "PurpleVK è un driver GPU gratuito, quello con cui il gioco è stato provato di più, ma su una Adreno 740. Sulla tua GPU (Adreno %d) non è ancora stato provato: il gioco può andare meglio o peggio.", "O PurpleVK é um driver de GPU gratuito, e o jogo foi mais testado com ele, mas em uma Adreno 740. Ele ainda não foi testado na sua GPU (Adreno %d): o jogo pode rodar melhor ou pior.", "PurpleVKは無料のGPUドライバーで、このドライバーで最も多くテストしましたが、Adreno 740でのことです。お使いのGPU（Adreno %d）ではまだテストしていません。動作が良くなることも悪くなることもあります。", "PurpleVK는 무료 GPU 드라이버이며 게임을 가장 많이 테스트한 드라이버이지만, Adreno 740에서 테스트했습니다. 사용 중인 GPU(Adreno %d)에서는 아직 테스트하지 않아 게임이 더 잘 돌아갈 수도, 더 나빠질 수도 있습니다.", "PurpleVK 是免费的 GPU 驱动，游戏用它测试得最多，但那是在 Adreno 740 上。在你的 GPU（Adreno %d）上尚未测试：游戏运行效果可能更好，也可能更差。", "PurpleVK 是免費的 GPU 驅動程式，遊戲用它測試得最多，但那是在 Adreno 740 上。在你的 GPU（Adreno %d）上尚未測試：遊戲執行效果可能更好，也可能更差。");
        put("Install the PurpleVK driver?", "Installer le pilote PurpleVK ?", "PurpleVK-Treiber installieren?", "Installare il driver PurpleVK?", "Instalar o driver PurpleVK?", "PurpleVKドライバーをインストールしますか？", "PurpleVK 드라이버를 설치할까요?", "安装 PurpleVK 驱动？", "安裝 PurpleVK 驅動程式？");
        put("It is downloaded from its maker's page on GitHub. Only this app uses it, and you can remove it at any time under \"Game setup\".", "Il est téléchargé depuis la page de son auteur sur GitHub. Seule cette application l'utilise, et vous pouvez le retirer à tout moment dans « Préparation du jeu ».", "Er wird von der GitHub-Seite seines Autors heruntergeladen. Nur diese App verwendet ihn, und du kannst ihn jederzeit unter „Spiel einrichten“ entfernen.", "Viene scaricato dalla pagina GitHub del suo autore. Lo usa solo questa app, e puoi rimuoverlo quando vuoi in «Preparazione del gioco».", "Ele é baixado da página do autor no GitHub. Só este app o usa, e você pode removê-lo quando quiser em “Preparação do jogo”.", "作者のGitHubページからダウンロードします。使うのはこのアプリだけで、「ゲームの準備」からいつでも外せます。", "제작자의 GitHub 페이지에서 다운로드합니다. 이 앱만 사용하며, '게임 준비'에서 언제든지 제거할 수 있습니다.", "将从作者的 GitHub 页面下载。只有本应用会使用它，你可以随时在“游戏准备”中移除。", "將從作者的 GitHub 頁面下載。只有本應用程式會使用它，你可以隨時在「遊戲準備」中移除。");
        put("Download and install", "Télécharger et installer", "Herunterladen und installieren", "Scarica e installa", "Baixar e instalar", "ダウンロードしてインストール", "다운로드 및 설치", "下载并安装", "下載並安裝");
        put("Not now", "Pas maintenant", "Nicht jetzt", "Non ora", "Agora não", "今はしない", "나중에", "暂不", "暫時不要");
        put("Don't show again", "Ne plus afficher", "Nicht mehr anzeigen", "Non mostrare più", "Não mostrar de novo", "今後表示しない", "다시 표시하지 않기", "不再显示", "不再顯示");
        put("Downloading…", "Téléchargement…", "Wird heruntergeladen…", "Download in corso…", "Baixando…", "ダウンロード中…", "다운로드 중…", "正在下载…", "正在下載…");
        put("Downloading (%d of %d MB)…", "Téléchargement (%d sur %d Mo)…", "Herunterladen (%d von %d MB)…", "Download (%d di %d MB)…", "Baixando (%d de %d MB)…", "ダウンロード中（%d / %d MB）…", "다운로드 중 (%d / %dMB)…", "正在下载（%d / %d MB）…", "正在下載（%d / %d MB）…");
        put("There is no internet connection.", "Pas de connexion Internet.", "Keine Internetverbindung.", "Connessione a Internet assente.", "Sem conexão com a internet.", "インターネットに接続されていません。", "인터넷에 연결되어 있지 않습니다.", "没有网络连接。", "沒有網路連線。");
        put("PurpleVK installed", "PurpleVK installé", "PurpleVK installiert", "PurpleVK installato", "PurpleVK instalado", "PurpleVKをインストールしました", "PurpleVK 설치됨", "PurpleVK 已安装", "PurpleVK 已安裝");
        put("Close the app completely and open it again to use it.", "Fermez complètement l'application et rouvrez-la pour l'utiliser.", "Schließe die App ganz und öffne sie wieder, um ihn zu verwenden.", "Chiudi del tutto l'app e riaprila per usarlo.", "Feche o app por completo e abra-o de novo para usá-lo.", "使うには、アプリを完全に終了してからもう一度開いてください。", "사용하려면 앱을 완전히 종료한 뒤 다시 여세요.", "请完全关闭应用后重新打开，即可使用。", "請完全關閉應用程式後重新開啟，即可使用。");
        put("The game uses it from now on. If something goes wrong, remove it under \"Game setup\".", "Le jeu l'utilise désormais. En cas de problème, retirez-le dans « Préparation du jeu ».", "Das Spiel verwendet ihn ab jetzt. Wenn etwas nicht stimmt, entferne ihn unter „Spiel einrichten“.", "Da ora il gioco lo usa. Se qualcosa non va, rimuovilo in «Preparazione del gioco».", "O jogo o usa a partir de agora. Se algo der errado, remova-o em “Preparação do jogo”.", "これ以降、ゲームで使われます。問題があれば「ゲームの準備」で外してください。", "이제부터 게임이 이 드라이버를 사용합니다. 문제가 생기면 '게임 준비'에서 제거하세요.", "游戏从现在起使用它。如果出现问题，请在“游戏准备”中移除。", "遊戲從現在起使用它。如果出現問題，請在「遊戲準備」中移除。");
        put("PurpleVK could not be installed", "Impossible d'installer PurpleVK", "PurpleVK konnte nicht installiert werden", "Impossibile installare PurpleVK", "Não foi possível instalar o PurpleVK", "PurpleVKをインストールできませんでした", "PurpleVK를 설치하지 못했습니다", "无法安装 PurpleVK", "無法安裝 PurpleVK");
        put("The game also runs with the system's driver. You can download PurpleVK yourself and choose it with \"Import driver\".", "Le jeu fonctionne aussi avec le pilote du système. Vous pouvez télécharger PurpleVK vous-même et le choisir avec « Importer un pilote ».", "Das Spiel läuft auch mit dem Treiber des Systems. Du kannst PurpleVK selbst herunterladen und mit „Treiber importieren“ auswählen.", "Il gioco funziona anche con il driver di sistema. Puoi scaricare PurpleVK da te e sceglierlo con «Importa driver».", "O jogo também roda com o driver do sistema. Você pode baixar o PurpleVK por conta própria e escolhê-lo em “Importar driver”.", "ゲームはシステム標準のドライバーでも動きます。PurpleVKを自分でダウンロードし、「ドライバーを読み込む」で選ぶこともできます。", "게임은 시스템 드라이버로도 실행됩니다. PurpleVK를 직접 다운로드한 뒤 '드라이버 가져오기'에서 선택할 수도 있습니다.", "游戏用系统自带的驱动也能运行。你也可以自行下载 PurpleVK，然后通过“导入驱动”选择它。", "遊戲用系統內建的驅動程式也能執行。你也可以自行下載 PurpleVK，再透過「匯入驅動程式」選擇它。");
        put("Open its page", "Ouvrir sa page", "Seite öffnen", "Apri la sua pagina", "Abrir a página", "ページを開く", "페이지 열기", "打开其页面", "開啟其頁面");
        put("Continue", "Continuer", "Weiter", "Continua", "Continuar", "続ける", "계속", "继续", "繼續");
        put("GPU driver: %s", "Pilote GPU : %s", "GPU-Treiber: %s", "Driver GPU: %s", "Driver de GPU: %s", "GPUドライバー：%s", "GPU 드라이버: %s", "GPU 驱动：%s", "GPU 驅動程式：%s");
        put("GPU driver (optional): the system's", "Pilote GPU (facultatif) : celui du système", "GPU-Treiber (optional): der des Systems", "Driver GPU (facoltativo): quello di sistema", "Driver de GPU (opcional): o do sistema", "GPUドライバー（任意）：システム標準", "GPU 드라이버 (선택): 시스템 기본", "GPU 驱动（可选）：系统自带", "GPU 驅動程式（選用）：系統內建");
        put("Get MaliSX2", "Obtenir MaliSX2", "MaliSX2 holen", "Scarica MaliSX2", "Baixar MaliSX2", "MaliSX2を入手", "MaliSX2 받기", "获取 MaliSX2", "取得 MaliSX2");
        put("There are custom drivers only for Adreno and Mali GPUs, not for this one.", "Il n'existe des pilotes personnalisés que pour les GPU Adreno et Mali, pas pour celui-ci.", "Eigene Treiber gibt es nur für Adreno- und Mali-GPUs, nicht für diese.", "Esistono driver personalizzati solo per GPU Adreno e Mali, non per questa.", "Só há drivers personalizados para GPUs Adreno e Mali, não para esta.", "カスタムドライバーがあるのはAdrenoとMaliのGPUだけで、このGPU用はありません。", "사용자 드라이버는 Adreno와 Mali GPU용만 있으며, 이 GPU용은 없습니다.", "自定义驱动仅有适用于 Adreno 和 Mali GPU 的，没有适用于此 GPU 的。", "自訂驅動程式僅有適用於 Adreno 和 Mali GPU 的，沒有適用於此 GPU 的。");
        put("Experimental: MaliSX2, a driver for Mali GPUs (a .zip). The game has not been tested with it yet: it may run better or worse than with the system's, or not start.", "Expérimental : MaliSX2, un pilote pour GPU Mali (un .zip). Le jeu n'a pas encore été testé avec : il peut tourner mieux ou moins bien qu'avec celui du système, ou ne pas démarrer.", "Experimentell: MaliSX2, ein Treiber für Mali-GPUs (eine .zip). Das Spiel wurde damit noch nicht getestet: Es kann besser oder schlechter laufen als mit dem des Systems oder gar nicht starten.", "Sperimentale: MaliSX2, un driver per GPU Mali (un .zip). Il gioco non è ancora stato provato con questo driver: può andare meglio o peggio che con quello di sistema, o non avviarsi.", "Experimental: MaliSX2, um driver para GPUs Mali (um .zip). O jogo ainda não foi testado com ele: pode rodar melhor ou pior do que com o do sistema, ou não iniciar.", "実験的：MaliSX2（Mali GPU用ドライバー、.zip）。このドライバーではまだテストしていません。システム標準より良くなることも悪くなることもあり、起動しない場合もあります。", "실험적: Mali GPU용 드라이버 MaliSX2(.zip). 아직 이 드라이버로 게임을 테스트하지 않았습니다. 시스템 드라이버보다 나을 수도, 나쁠 수도 있고 시작되지 않을 수도 있습니다.", "实验性：MaliSX2，适用于 Mali GPU 的驱动（.zip）。游戏尚未用它测试过：运行效果可能比系统自带的好，也可能更差，或者无法启动。", "實驗性：MaliSX2，適用於 Mali GPU 的驅動程式（.zip）。遊戲尚未用它測試過：執行效果可能比系統內建的好，也可能更差，或者無法啟動。");
        put("This driver is for another kind of GPU.", "Ce pilote est destiné à un autre type de GPU.", "Dieser Treiber ist für eine andere Art von GPU.", "Questo driver è per un altro tipo di GPU.", "Este driver é para outro tipo de GPU.", "このドライバーは別の種類のGPU用です。", "이 드라이버는 다른 종류의 GPU용입니다.", "此驱动适用于其他类型的 GPU。", "此驅動程式適用於其他類型的 GPU。");
        put("MaliSX2 %s makes Pixel phones restart. Get version %s or a newer one.", "MaliSX2 %s fait redémarrer les téléphones Pixel. Prenez la version %s ou une plus récente.", "MaliSX2 %s lässt Pixel-Handys neu starten. Nimm Version %s oder eine neuere.", "MaliSX2 %s fa riavviare i telefoni Pixel. Scarica la versione %s o una più recente.", "O MaliSX2 %s faz os celulares Pixel reiniciarem. Baixe a versão %s ou uma mais nova.", "MaliSX2 %sを使うとPixelが再起動します。バージョン%s以降を入手してください。", "MaliSX2 %s은(는) Pixel 휴대전화를 재부팅시킵니다. 버전 %s 이상을 받으세요.", "MaliSX2 %s 会导致 Pixel 手机重启。请获取 %s 或更新的版本。", "MaliSX2 %s 會導致 Pixel 手機重新啟動。請取得 %s 或更新的版本。");
        put("Recommended for your GPU (Adreno 740): PurpleVK, a Turnip driver. The game was tested most with it. The system's driver works too.", "Recommandé pour votre GPU (Adreno 740) : PurpleVK, un pilote Turnip. C'est avec lui que le jeu a été le plus testé. Le pilote du système fonctionne aussi.", "Empfohlen für deine GPU (Adreno 740): PurpleVK, ein Turnip-Treiber. Damit wurde das Spiel am meisten getestet. Der Treiber des Systems geht auch.", "Consigliato per la tua GPU (Adreno 740): PurpleVK, un driver Turnip. È quello con cui il gioco è stato provato di più. Funziona anche quello di sistema.", "Recomendado para sua GPU (Adreno 740): PurpleVK, um driver Turnip. Foi com ele que o jogo foi mais testado. O driver do sistema também funciona.", "このGPU（Adreno 740）にはTurnipドライバーのPurpleVKがおすすめです。最も多くテストしたドライバーです。システム標準のドライバーでも動きます。", "이 GPU(Adreno 740)에는 Turnip 드라이버인 PurpleVK를 권장합니다. 게임을 가장 많이 테스트한 드라이버입니다. 시스템 드라이버로도 작동합니다.", "推荐用于你的 GPU（Adreno 740）：PurpleVK，一款 Turnip 驱动。游戏用它测试得最多。系统自带的驱动也可以用。", "推薦用於你的 GPU（Adreno 740）：PurpleVK，一款 Turnip 驅動程式。遊戲用它測試得最多。系統內建的驅動程式也可以用。");
        put("Recommended if the picture looks wrong or the game closes: a Turnip driver made for your Adreno GPU (a .zip).", "Recommandé si l'image est incorrecte ou si le jeu se ferme : un pilote Turnip fait pour votre GPU Adreno (un .zip).", "Empfohlen, wenn das Bild falsch aussieht oder das Spiel abstürzt: ein Turnip-Treiber für deine Adreno-GPU (eine .zip).", "Consigliato se l'immagine è sbagliata o il gioco si chiude: un driver Turnip fatto per la tua GPU Adreno (un .zip).", "Recomendado se a imagem ficar errada ou o jogo fechar: um driver Turnip feito para sua GPU Adreno (um .zip).", "画面がおかしい場合やゲームが落ちる場合は、お使いのAdreno GPU向けのTurnipドライバー（.zip）をおすすめします。", "화면이 이상하거나 게임이 종료되면 사용 중인 Adreno GPU용 Turnip 드라이버(.zip)를 권장합니다.", "如果画面异常或游戏闪退，建议使用适合你的 Adreno GPU 的 Turnip 驱动（.zip）。", "如果畫面異常或遊戲閃退，建議使用適合你的 Adreno GPU 的 Turnip 驅動程式（.zip）。");
        put("%s\n\nClose the app completely and open it again. To go back to the system driver press Remove.", "%s\n\nFermez complètement l'application et rouvrez-la. Pour revenir au pilote du système, appuyez sur Retirer.", "%s\n\nSchließe die App ganz und öffne sie wieder. Zurück zum Treiber des Systems geht es mit „Entfernen“.", "%s\n\nChiudi del tutto l'app e riaprila. Per tornare al driver di sistema premi Rimuovi.", "%s\n\nFeche o app por completo e abra-o de novo. Para voltar ao driver do sistema, toque em Remover.", "%s\n\nアプリを完全に終了してから開き直してください。システム標準のドライバーに戻すには「外す」を押します。", "%s\n\n앱을 완전히 닫았다가 다시 여세요. 시스템 드라이버로 돌아가려면 '제거'를 누르세요.", "%s\n\n请完全关闭应用后重新打开。要恢复系统驱动，请按“移除”。", "%s\n\n請完全關閉應用程式後重新開啟。要恢復系統驅動程式，請按「移除」。");
        put("%s\n\nThe game uses it when you press Play. To go back to the system driver press Remove.", "%s\n\nLe jeu l'utilise au prochain lancement. Pour revenir au pilote du système, appuyez sur Retirer.", "%s\n\nDas Spiel verwendet ihn beim nächsten Start. Zurück zum Treiber des Systems geht es mit „Entfernen“.", "%s\n\nIl gioco lo usa dal prossimo avvio. Per tornare al driver di sistema premi Rimuovi.", "%s\n\nO jogo o usa no próximo início. Para voltar ao driver do sistema, toque em Remover.", "%s\n\n次回のゲーム起動時から使われます。システム標準のドライバーに戻すには「外す」を押します。", "%s\n\n다음 게임 시작부터 사용됩니다. 시스템 드라이버로 돌아가려면 '제거'를 누르세요.", "%s\n\n下次启动游戏时生效。要恢复系统驱动，请按“移除”。", "%s\n\n下次啟動遊戲時生效。要恢復系統驅動程式，請按「移除」。");
        // The icon
        put("Icon", "Icône", "Symbol", "Icona", "Ícone", "アイコン", "아이콘", "图标", "圖示");
        put("Choose a picture", "Choisir une image", "Bild auswählen", "Scegli un'immagine", "Escolher uma imagem", "画像を選択", "이미지 선택", "选择图片", "選擇圖片");
        put("Your home screen does not support shortcuts.", "Votre écran d'accueil ne prend pas en charge les raccourcis.", "Dein Startbildschirm unterstützt keine Verknüpfungen.", "La tua schermata Home non supporta le scorciatoie.", "Sua tela inicial não aceita atalhos.", "ホーム画面がショートカットに対応していません。", "홈 화면이 바로가기를 지원하지 않습니다.", "你的主屏幕不支持快捷方式。", "你的主畫面不支援捷徑。");
        put("Accept the prompt to put the shortcut with your picture on the home screen. The icon in the app drawer stays: Android does not let an app change its own.", "Acceptez la demande pour placer le raccourci avec votre image sur l'écran d'accueil. L'icône du tiroir d'applications ne change pas : Android ne laisse pas une app changer la sienne.", "Bestätige die Anfrage, um die Verknüpfung mit deinem Bild auf den Startbildschirm zu legen. Das Symbol in der App-Übersicht bleibt: Android lässt Apps ihr eigenes nicht ändern.", "Accetta la richiesta per mettere la scorciatoia con la tua immagine nella schermata Home. L'icona nel cassetto delle app resta: Android non lascia che un'app cambi la propria.", "Aceite o aviso para colocar o atalho com sua imagem na tela inicial. O ícone na gaveta de apps continua: o Android não deixa um app mudar o próprio.", "表示される確認を許可すると、画像付きのショートカットがホーム画面に追加されます。アプリ一覧のアイコンは変わりません（Android ではアプリが自分のアイコンを変更できません）。", "확인 창을 수락하면 이미지가 들어간 바로가기가 홈 화면에 추가됩니다. 앱 서랍의 아이콘은 그대로입니다(Android 는 앱이 자신의 아이콘을 바꾸지 못하게 합니다).", "接受提示即可将带有你图片的快捷方式放到主屏幕。应用抽屉中的图标不变：Android 不允许应用更改自己的图标。", "接受提示即可將帶有你圖片的捷徑放到主畫面。應用程式抽屜中的圖示不變：Android 不允許應用程式更改自己的圖示。");
        put("That picture could not be used.", "Impossible d'utiliser cette image.", "Dieses Bild kann nicht verwendet werden.", "Impossibile usare quell'immagine.", "Não foi possível usar essa imagem.", "その画像は使用できませんでした。", "그 이미지를 사용할 수 없습니다.", "无法使用该图片。", "無法使用該圖片。");
        // Game setup, preparing the game, and the settings that had none
        put("1/2 of the light volumes", "1/2 des volumes de lumière", "1/2 der Lichtvolumen", "1/2 dei volumi di luce", "1/2 dos volumes de luz", "ライトボリュームの1/2", "라이트 볼륨의 1/2", "1/2 的光照体积", "1/2 的光照體積");
        put("1/8 (fastest)", "1/8 (le plus rapide)", "1/8 (am schnellsten)", "1/8 (il più veloce)", "1/8 (o mais rápido)", "1/8（最速）", "1/8 (가장 빠름)", "1/8（最快）", "1/8（最快）");
        put("128 MB (Large maps / 8 GB+ RAM)", "128 Mo (grandes cartes / 8 Go de RAM ou plus)", "128 MB (große Karten / ab 8 GB RAM)", "128 MB (mappe grandi / 8 GB di RAM o più)", "128 MB (mapas grandes / 8 GB de RAM ou mais)", "128 MB（広いマップ / RAM 8 GB以上）", "128 MB (넓은 맵 / RAM 8 GB 이상)", "128 MB（大型地图 / 8 GB 以上内存）", "128 MB（大型地圖 / 8 GB 以上記憶體）");
        put("20 times a second (less battery)", "20 fois par seconde (moins de batterie)", "20-mal pro Sekunde (weniger Akkuverbrauch)", "20 volte al secondo (meno batteria)", "20 vezes por segundo (menos bateria)", "1秒に20回（省電力）", "초당 20회 (배터리 절약)", "每秒 20 次（更省电）", "每秒 20 次（更省電）");
        put("256 MB (12 GB+ RAM)", "256 Mo (12 Go de RAM ou plus)", "256 MB (ab 12 GB RAM)", "256 MB (12 GB di RAM o più)", "256 MB (12 GB de RAM ou mais)", "256 MB（RAM 12 GB以上）", "256 MB (RAM 12 GB 이상)", "256 MB（12 GB 以上内存）", "256 MB（12 GB 以上記憶體）");
        put("30 times a second (less battery)", "30 fois par seconde (moins de batterie)", "30-mal pro Sekunde (weniger Akkuverbrauch)", "30 volte al secondo (meno batteria)", "30 vezes por segundo (menos bateria)", "1秒に30回（省電力）", "초당 30회 (배터리 절약)", "每秒 30 次（更省电）", "每秒 30 次（更省電）");
        put("3D upscaling", "Mise à l'échelle 3D", "3D-Hochskalierung", "Upscaling 3D", "Upscaling 3D", "3Dアップスケーリング", "3D 업스케일링", "3D 放大", "3D 放大");
        put("50% (smoother)", "50 % (plus fluide)", "50 % (flüssiger)", "50% (più fluido)", "50% (mais fluido)", "50%（より滑らか）", "50% (더 부드러움)", "50%（更流畅）", "50%（更流暢）");
        put("64 MB (4-6 GB devices)", "64 Mo (appareils de 4 à 6 Go)", "64 MB (Geräte mit 4-6 GB)", "64 MB (dispositivi da 4-6 GB)", "64 MB (aparelhos de 4 a 6 GB)", "64 MB（4～6 GBの端末）", "64 MB (4~6 GB 기기)", "64 MB（4-6 GB 设备）", "64 MB（4-6 GB 裝置）");
        put("100% (always full)", "100 % (toujours complète)", "100 % (immer voll)", "100% (sempre piena)", "100% (sempre completa)", "100%（常にフル）", "100% (항상 최대)", "100%（始终完整）", "100%（一律完整）");
        put("83% (the game's)", "83 % (celle du jeu)", "83 % (die des Spiels)", "83% (quella del gioco)", "83% (a do jogo)", "83%（ゲーム本来の値）", "83% (게임 기본값)", "83%（游戏原本的值）", "83%（遊戲原本的值）");
        put("Always at the minimum dynamic resolution (less power)", "Toujours à la résolution dynamique minimale (moins de consommation)", "Immer mit der minimalen dynamischen Auflösung (weniger Verbrauch)", "Sempre alla risoluzione dinamica minima (meno consumo)", "Sempre na resolução dinâmica mínima (menos consumo)", "常に最低動的解像度（省電力）", "항상 최소 동적 해상도 (전력 절약)", "始终使用最低动态分辨率（更省电）", "一律使用最低動態解析度（更省電）");
        put("Ambient light fix", "Correction de la lumière ambiante", "Korrektur des Umgebungslichts", "Correzione della luce ambientale", "Correção da luz ambiente", "環境光の修正", "주변광 수정", "环境光修正", "環境光修正");
        put("Automatic (by the device's RAM)", "Automatique (selon la RAM de l'appareil)", "Automatisch (nach dem RAM des Geräts)", "Automatico (in base alla RAM del dispositivo)", "Automático (conforme a RAM do aparelho)", "自動（端末のRAMに応じる）", "자동 (기기 RAM 기준)", "自动（按设备内存）", "自動（依裝置記憶體）");
        put("Back", "Retour", "Zurück", "Indietro", "Voltar", "戻る", "뒤로", "返回", "返回");
        put("Back button in the game", "Bouton Retour en jeu", "Zurück-Taste im Spiel", "Tasto Indietro nel gioco", "Botão Voltar no jogo", "ゲーム中の戻るボタン", "게임 중 뒤로 버튼", "游戏中的返回键", "遊戲中的返回鍵");
        put("D-pad while you play", "Croix directionnelle en jeu", "Steuerkreuz im Spiel", "Croce direzionale nel gioco", "Direcional no jogo", "プレイ中の方向ボタン", "플레이 중 방향 버튼", "游戏中的方向键", "遊戲中的方向鍵");
        put("The game's (normal)", "Celle du jeu (normal)", "Wie im Spiel (normal)", "Quella del gioco (normale)", "O do jogo (normal)", "ゲーム本来の操作（通常）", "게임 기본 기능 (기본)", "游戏自带功能（正常）", "遊戲內建功能（正常）");
        put("Camera and pod fire (up: camera closer, down: further away, right: constant pod fire on or off)",
                "Caméra et tir du pod (haut : caméra plus proche, bas : plus loin, droite : tir continu du pod activé ou non)",
                "Kamera und Pod-Feuer (oben: Kamera näher, unten: weiter weg, rechts: Dauerfeuer des Pods an oder aus)",
                "Telecamera e fuoco del pod (su: telecamera più vicina, giù: più lontana, destra: fuoco continuo del pod sì o no)",
                "Câmera e tiro do pod (cima: câmera mais perto, baixo: mais longe, direita: tiro contínuo do pod ligado ou não)",
                "カメラとポッドの射撃（上：カメラを近づける、下：遠ざける、右：ポッドの連続射撃のオン／オフ）",
                "카메라와 포드 사격 (위: 카메라 가까이, 아래: 멀리, 오른쪽: 포드 연속 사격 켬/끔)",
                "镜头与辅助机射击（上：拉近镜头，下：拉远镜头，右：开关辅助机持续射击）",
                "鏡頭與輔助機射擊（上：拉近鏡頭，下：拉遠鏡頭，右：開關輔助機持續射擊）");
        put("Base game (.xci / .nsp / .nsz)", "Jeu de base (.xci / .nsp / .nsz)", "Basisspiel (.xci / .nsp / .nsz)", "Gioco base (.xci / .nsp / .nsz)", "Jogo base (.xci / .nsp / .nsz)", "ゲーム本体 (.xci / .nsp / .nsz)", "본편 (.xci / .nsp / .nsz)", "游戏本体 (.xci / .nsp / .nsz)", "遊戲本體 (.xci / .nsp / .nsz)");
        put("Base game: %s. Update 1.0.3 (.nsp / .nsz, v131072) is missing.", "Jeu de base : %s. Il manque la mise à jour 1.0.3 (.nsp / .nsz, v131072).", "Basisspiel: %s. Das Update 1.0.3 (.nsp / .nsz, v131072) fehlt.", "Gioco base: %s. Manca l'aggiornamento 1.0.3 (.nsp / .nsz, v131072).", "Jogo base: %s. Falta a atualização 1.0.3 (.nsp / .nsz, v131072).", "ゲーム本体：%s。更新データ1.0.3（.nsp / .nsz、v131072）がありません。", "본편: %s. 업데이트 1.0.3(.nsp / .nsz, v131072)이 없습니다.", "游戏本体：%s。缺少更新 1.0.3（.nsp / .nsz，v131072）。", "遊戲本體：%s。缺少更新 1.0.3（.nsp / .nsz，v131072）。");
        put("Checked: the game matches the original.", "Vérifié : le jeu est identique à l'original.", "Geprüft: Das Spiel stimmt mit dem Original überein.", "Verificato: il gioco corrisponde all'originale.", "Verificado: o jogo corresponde ao original.", "確認済み：ゲームは元のデータと一致しています。", "확인됨: 게임이 원본과 일치합니다.", "已检查：游戏与原版一致。", "已檢查：遊戲與原版一致。");
        put("Choose", "Choisir", "Auswählen", "Scegli", "Escolher", "選択", "선택", "选择", "選擇");
        put("Choose a .nsz file.", "Choisissez un fichier .nsz.", "Wähle eine .nsz-Datei.", "Scegli un file .nsz.", "Escolha um arquivo .nsz.", ".nszファイルを選んでください。", ".nsz 파일을 선택하세요.", "请选择 .nsz 文件。", "請選擇 .nsz 檔案。");
        put("Choose prod.keys", "Choisir prod.keys", "prod.keys auswählen", "Scegli prod.keys", "Escolher prod.keys", "prod.keysを選択", "prod.keys 선택", "选择 prod.keys", "選擇 prod.keys");
        put("Choose the base game", "Choisir le jeu de base", "Basisspiel auswählen", "Scegli il gioco base", "Escolher o jogo base", "ゲーム本体を選択", "본편 선택", "选择游戏本体", "選擇遊戲本體");
        put("Choose the base game and your keys first.", "Choisissez d'abord le jeu de base et vos clés.", "Wähle zuerst das Basisspiel und deine Schlüssel.", "Scegli prima il gioco base e le tue chiavi.", "Escolha antes o jogo base e as suas chaves.", "先にゲーム本体とキーを選んでください。", "먼저 본편과 키를 선택하세요.", "请先选择游戏本体和你的密钥。", "請先選擇遊戲本體和你的金鑰。");
        put("Choose the base game's .xci, .nsp or .nsz (the big one, not the update).", "Choisissez le .xci, .nsp ou .nsz du jeu de base (le gros fichier, pas la mise à jour).", "Wähle die .xci, .nsp oder .nsz des Basisspiels (die große Datei, nicht das Update).", "Scegli il file .xci, .nsp o .nsz del gioco base (quello grande, non l'aggiornamento).", "Escolha o .xci, .nsp ou .nsz do jogo base (o arquivo grande, não a atualização).", "ゲーム本体の .xci、.nsp または .nsz を選んでください（更新データではなく、大きい方）。", "본편의 .xci, .nsp 또는 .nsz를 선택하세요(업데이트가 아닌 큰 파일).", "请选择游戏本体的 .xci、.nsp 或 .nsz（大的那个，不是更新）。", "請選擇遊戲本體的 .xci、.nsp 或 .nsz（大的那個，不是更新）。");
        put("Choose update 1.0.3", "Choisir la mise à jour 1.0.3", "Update 1.0.3 auswählen", "Scegli l'aggiornamento 1.0.3", "Escolher a atualização 1.0.3", "更新データ1.0.3を選択", "업데이트 1.0.3 선택", "选择更新 1.0.3", "選擇更新 1.0.3");
        put("Choose update 1.0.3's .nsp or .nsz (v131072, about 24 MB).", "Choisissez le .nsp ou .nsz de la mise à jour 1.0.3 (v131072, environ 24 Mo).", "Wähle die .nsp oder .nsz des Updates 1.0.3 (v131072, etwa 24 MB).", "Scegli il .nsp o .nsz dell'aggiornamento 1.0.3 (v131072, circa 24 MB).", "Escolha o .nsp ou .nsz da atualização 1.0.3 (v131072, cerca de 24 MB).", "更新データ1.0.3の .nsp または .nsz を選んでください（v131072、約24 MB）。", "업데이트 1.0.3의 .nsp 또는 .nsz를 선택하세요(v131072, 약 24 MB).", "请选择更新 1.0.3 的 .nsp 或 .nsz（v131072，约 24 MB）。", "請選擇更新 1.0.3 的 .nsp 或 .nsz（v131072，約 24 MB）。");
        put("Choose your NieR:Automata The End of YoRHa Edition base game (.xci, .nsp or .nsz), then your keys, and update 1.0.3 if that file does not have it inside. The app prepares the game once (about 12 GB of storage).", "Choisissez votre jeu de base NieR:Automata The End of YoRHa Edition (.xci, .nsp ou .nsz), puis vos clés, et la mise à jour 1.0.3 si ce fichier ne la contient pas. L'application prépare le jeu une seule fois (environ 12 Go de stockage).", "Wähle dein Basisspiel NieR:Automata The End of YoRHa Edition (.xci, .nsp oder .nsz), dann deine Schlüssel und das Update 1.0.3, falls es nicht in der Datei enthalten ist. Die App bereitet das Spiel einmal vor (etwa 12 GB Speicher).", "Scegli il tuo gioco base NieR:Automata The End of YoRHa Edition (.xci, .nsp o .nsz), poi le tue chiavi e l'aggiornamento 1.0.3 se quel file non lo contiene. L'app prepara il gioco una sola volta (circa 12 GB di spazio).", "Escolha o seu jogo base NieR:Automata The End of YoRHa Edition (.xci, .nsp ou .nsz), depois as suas chaves e a atualização 1.0.3, se esse arquivo não a tiver dentro. O app prepara o jogo uma única vez (cerca de 12 GB de armazenamento).", "NieR:Automata The End of YoRHa Editionのゲーム本体（.xci、.nsp または .nsz）、次にキー、そのファイルに含まれていなければ更新データ1.0.3を選んでください。ゲームの準備は一度だけです（約12 GBの容量が必要）。", "NieR:Automata The End of YoRHa Edition 본편(.xci, .nsp 또는 .nsz)을 선택한 다음 키를 선택하고, 그 파일에 업데이트 1.0.3이 없으면 업데이트도 선택하세요. 게임 준비는 한 번만 합니다(저장 공간 약 12 GB).", "请选择你的 NieR:Automata The End of YoRHa Edition 游戏本体（.xci、.nsp 或 .nsz），然后选择你的密钥；如果该文件不含更新 1.0.3，再选择更新。应用只需准备一次游戏（约 12 GB 存储空间）。", "請選擇你的 NieR:Automata The End of YoRHa Edition 遊戲本體（.xci、.nsp 或 .nsz），然後選擇你的金鑰；如果該檔案不含更新 1.0.3，再選擇更新。應用程式只需準備一次遊戲（約 12 GB 儲存空間）。");
        put("Convert a .nsz to .nsp", "Convertir un .nsz en .nsp", ".nsz in .nsp umwandeln", "Converti un .nsz in .nsp", "Converter um .nsz em .nsp", ".nszを.nspに変換", ".nsz를 .nsp로 변환", "将 .nsz 转换为 .nsp", "將 .nsz 轉換為 .nsp");
        put("Converting (%d of %d MB)…", "Conversion (%d sur %d Mo)…", "Umwandeln (%d von %d MB)…", "Conversione (%d di %d MB)…", "Convertendo (%d de %d MB)…", "変換中（%d / %d MB）…", "변환 중(%d / %d MB)…", "正在转换（%d / %d MB）…", "正在轉換（%d / %d MB）…");
        put("Converting to .nsp", "Conversion en .nsp", "Umwandlung in .nsp", "Conversione in .nsp", "Convertendo para .nsp", ".nspに変換中", ".nsp로 변환 중", "正在转换为 .nsp", "正在轉換為 .nsp");
        put("Do not wait for the GPU's results (experimental)", "Ne pas attendre les résultats du GPU (expérimental)", "Nicht auf Ergebnisse der GPU warten (experimentell)", "Non attendere i risultati della GPU (sperimentale)", "Não esperar os resultados da GPU (experimental)", "GPUの結果を待たない（実験的）", "GPU 결과를 기다리지 않음 (실험적)", "不等待 GPU 的结果（实验性）", "不等待 GPU 的結果（實驗性）");
        put("Done. You can play now.", "Terminé. Vous pouvez jouer.", "Fertig. Du kannst jetzt spielen.", "Fatto. Ora puoi giocare.", "Pronto. Você já pode jogar.", "完了しました。プレイできます。", "완료. 이제 플레이할 수 있습니다.", "完成。现在可以开始游戏了。", "完成。現在可以開始遊戲了。");
        put("Done: Download/%s", "Terminé : Download/%s", "Fertig: Download/%s", "Fatto: Download/%s", "Pronto: Download/%s", "完了：Download/%s", "완료: Download/%s", "完成：Download/%s", "完成：Download/%s");
        put("Driver import failed", "Échec de l'importation du pilote", "Treiberimport fehlgeschlagen", "Importazione del driver non riuscita", "Falha ao importar o driver", "ドライバーの読み込みに失敗しました", "드라이버 가져오기 실패", "驱动导入失败", "驅動程式匯入失敗");
        put("Driver imported", "Pilote importé", "Treiber importiert", "Driver importato", "Driver importado", "ドライバーを読み込みました", "드라이버를 가져왔습니다", "驱动已导入", "驅動程式已匯入");
        put("Early start for the GPU (experimental)", "Départ anticipé du GPU (expérimental)", "Früherer Start für die GPU (experimentell)", "Avvio anticipato della GPU (sperimentale)", "Início antecipado da GPU (experimental)", "GPUの早期開始（実験的）", "GPU 조기 시작 (실험적)", "GPU 提前开始（实验性）", "GPU 提前開始（實驗性）");
        put("Even earlier", "Encore plus tôt", "Noch früher", "Ancora prima", "Ainda mais cedo", "さらに早く", "더 일찍", "更早", "更早");
        put("Every frame (normal)", "À chaque image (normal)", "Jedes Bild (normal)", "Ogni fotogramma (normale)", "A cada quadro (normal)", "毎フレーム（通常）", "매 프레임 (기본)", "每帧（正常）", "每個畫格（正常）");
        put("Extracting the game's shaders (%d of %d)…", "Extraction des shaders du jeu (%d sur %d)…", "Shader des Spiels werden entpackt (%d von %d)…", "Estrazione degli shader del gioco (%d di %d)…", "Extraindo os shaders do jogo (%d de %d)…", "ゲームのシェーダーを抽出中（%d / %d）…", "게임 셰이더 추출 중(%d / %d)…", "正在提取游戏着色器（%d / %d）…", "正在擷取遊戲著色器（%d / %d）…");
        put("FSR 1 (sharper; a little more work for the GPU)", "FSR 1 (plus net ; un peu plus de travail pour le GPU)", "FSR 1 (schärfer; etwas mehr Arbeit für die GPU)", "FSR 1 (più nitido; un po' più di lavoro per la GPU)", "FSR 1 (mais nítido; um pouco mais de trabalho para a GPU)", "FSR 1（よりくっきり。GPUの負荷が少し増加）", "FSR 1 (더 선명함, GPU 부하 약간 증가)", "FSR 1（更清晰；GPU 负担略增）", "FSR 1（更清晰；GPU 負擔略增）");
        put("FSR 1 without its sharpening (less work)", "FSR 1 sans accentuation (moins de travail)", "FSR 1 ohne Nachschärfen (weniger Arbeit)", "FSR 1 senza nitidezza aggiunta (meno lavoro)", "FSR 1 sem realce de nitidez (menos trabalho)", "FSR 1、シャープ化なし（負荷減）", "FSR 1, 선명화 없음 (부하 감소)", "FSR 1，不锐化（负担更小）", "FSR 1，不銳化（負擔更小）");
        put("Finishing…", "Finalisation…", "Wird abgeschlossen…", "Completamento…", "Finalizando…", "仕上げ中…", "마무리 중…", "正在完成…", "正在完成…");
        put("Full (the game's)", "Complète (celle du jeu)", "Voll (wie im Spiel)", "Completa (quella del gioco)", "Completa (a do jogo)", "すべて（ゲーム本来の設定）", "전체 (게임 기본값)", "完整（游戏原本的设置）", "完整（遊戲原本的設定）");
        put("GPU upload buffer (Streaming)", "Tampon d'envoi du GPU (streaming)", "GPU-Upload-Puffer (Streaming)", "Buffer di caricamento GPU (streaming)", "Buffer de envio da GPU (streaming)", "GPUアップロードバッファ（ストリーミング）", "GPU 업로드 버퍼 (스트리밍)", "GPU 上传缓冲区（流式加载）", "GPU 上傳緩衝區（串流載入）");
        put("Global illumination (experimental)", "Illumination globale (expérimental)", "Globale Beleuchtung (experimentell)", "Illuminazione globale (sperimentale)", "Iluminação global (experimental)", "グローバルイルミネーション（実験的）", "전역 조명 (실험적)", "全局光照（实验性）", "全域光照（實驗性）");
        put("Hidden (invisible but functional)", "Masquées (invisibles mais actives)", "Ausgeblendet (unsichtbar, aber nutzbar)", "Nascosti (invisibili ma funzionanti)", "Ocultos (invisíveis, mas funcionam)", "非表示（見えないが操作可能）", "숨김 (보이지 않지만 작동함)", "隐藏（不可见但可用）", "隱藏（不可見但可用）");
        put("Hide on-screen controls", "Masquer les commandes tactiles", "Touch-Steuerung ausblenden", "Nascondi i comandi touch", "Ocultar os controles na tela", "画面上の操作ボタンを隠す", "화면 조작 버튼 숨기기", "隐藏屏幕按键", "隱藏螢幕按鍵");
        put("It could not be converted: ", "Conversion impossible : ", "Umwandlung nicht möglich: ", "Impossibile convertire: ", "Não foi possível converter: ", "変換できませんでした：", "변환할 수 없습니다: ", "无法转换：", "無法轉換：");
        put("It could not be looked into: %s", "Impossible de regarder à l'intérieur : %s", "Der Inhalt konnte nicht gelesen werden: %s", "Impossibile guardare all'interno: %s", "Não foi possível olhar dentro: %s", "中身を確認できませんでした：%s", "내용을 확인할 수 없습니다: %s", "无法查看内容：%s", "無法查看內容：%s");
        put("It has no update inside.", "Il ne contient aucune mise à jour.", "Es ist kein Update enthalten.", "Non contiene alcun aggiornamento.", "Não tem nenhuma atualização dentro.", "更新データは含まれていません。", "업데이트가 들어 있지 않습니다.", "其中不含更新。", "其中不含更新。");
        put("It has update v%d inside, but 1.0.3 (v131072) is needed.", "Il contient la mise à jour v%d, mais il faut la 1.0.3 (v131072).", "Update v%d ist enthalten, benötigt wird aber 1.0.3 (v131072).", "Contiene l'aggiornamento v%d, ma serve l'1.0.3 (v131072).", "Tem a atualização v%d dentro, mas é necessária a 1.0.3 (v131072).", "更新データv%dが含まれていますが、1.0.3（v131072）が必要です。", "업데이트 v%d이(가) 들어 있지만 1.0.3(v131072)이 필요합니다.", "其中含有更新 v%d，但需要 1.0.3（v131072）。", "其中含有更新 v%d，但需要 1.0.3（v131072）。");
        put("Its update's title ID is %016X.", "L'ID de titre de sa mise à jour est %016X.", "Die Titel-ID seines Updates ist %016X.", "L'ID titolo del suo aggiornamento è %016X.", "O ID de título da atualização dele é %016X.", "その更新データのタイトルIDは%016Xです。", "해당 업데이트의 타이틀 ID는 %016X입니다.", "其更新的 Title ID 是 %016X。", "其更新的 Title ID 是 %016X。");
        put("Keep the app open until it ends. The .nsp goes to the Download folder; your .nsz is not changed.", "Gardez l'application ouverte jusqu'à la fin. Le .nsp va dans le dossier Download ; votre .nsz n'est pas modifié.", "Lass die App bis zum Ende geöffnet. Die .nsp kommt in den Ordner Download; deine .nsz bleibt unverändert.", "Tieni aperta l'app fino alla fine. Il .nsp va nella cartella Download; il tuo .nsz non cambia.", "Mantenha o app aberto até terminar. O .nsp vai para a pasta Download; o seu .nsz não muda.", "終わるまでアプリを開いたままにしてください。.nspはDownloadフォルダーに保存され、.nszは変更されません。", "끝날 때까지 앱을 열어 두세요. .nsp는 Download 폴더에 저장되며 .nsz는 바뀌지 않습니다.", "完成前请保持应用打开。.nsp 会存到 Download 文件夹；你的 .nsz 不会改变。", "完成前請保持應用程式開啟。.nsp 會存到 Download 資料夾；你的 .nsz 不會改變。");
        put("Keys (prod.keys)", "Clés (prod.keys)", "Schlüssel (prod.keys)", "Chiavi (prod.keys)", "Chaves (prod.keys)", "キー (prod.keys)", "키 (prod.keys)", "密钥 (prod.keys)", "金鑰 (prod.keys)");
        put("Lower the 3D resolution to hold the frame rate (experimental)", "Baisser la résolution 3D pour tenir la fréquence d'images (expérimental)", "3D-Auflösung senken, um die Bildrate zu halten (experimentell)", "Abbassa la risoluzione 3D per mantenere i fotogrammi al secondo (sperimentale)", "Baixar a resolução 3D para manter os quadros por segundo (experimental)", "フレームレート維持のため3D解像度を下げる（実験的）", "프레임 유지를 위해 3D 해상도 낮추기 (실험적)", "降低 3D 分辨率以保持帧率（实验性）", "降低 3D 解析度以維持影格率（實驗性）");
        put("Minimum dynamic resolution", "Résolution dynamique minimale", "Minimale dynamische Auflösung", "Risoluzione dinamica minima", "Resolução dinâmica mínima", "最低動的解像度", "최소 동적 해상도", "最低动态分辨率", "最低動態解析度");
        put("Minus button (Back opens the game's shortcut menu. A swipe from the right edge still opens these settings)", "Bouton moins (Retour ouvre le menu des raccourcis du jeu. Glisser depuis le bord droit ouvre toujours ces réglages)", "Minus-Taste (Zurück öffnet das Schnellmenü des Spiels. Wischen vom rechten Rand öffnet weiterhin diese Einstellungen)", "Pulsante meno (Indietro apre il menu rapido del gioco. Scorrere dal bordo destro apre comunque queste impostazioni)", "Botão menos (Voltar abre o menu de atalhos do jogo. Deslizar a partir da borda direita continua abrindo estes ajustes)", "マイナスボタン（戻るボタンでゲームのショートカットメニューを開きます。この設定は右端からのスワイプで開けます）", "마이너스 버튼 (뒤로 버튼으로 게임의 단축 메뉴를 엽니다. 이 설정은 오른쪽 가장자리에서 밀어 열 수 있습니다)", "减号键（返回键打开游戏的快捷菜单。从右边缘滑入仍可打开这些设置）", "減號鍵（返回鍵開啟遊戲的快捷選單。從右邊緣滑入仍可開啟這些設定）");
        put("Nearby only (experimental)", "Proches seulement (expérimental)", "Nur in der Nähe (experimentell)", "Solo vicine (sperimentale)", "Só as próximas (experimental)", "近くのみ（実験的）", "가까운 것만 (실험적)", "仅近处（实验性）", "僅近處（實驗性）");
        put("No .so file inside", "Aucun fichier .so à l'intérieur", "Keine .so-Datei enthalten", "Nessun file .so all'interno", "Nenhum arquivo .so dentro", ".soファイルが含まれていません", ".so 파일이 없습니다", "其中没有 .so 文件", "其中沒有 .so 檔案");
        put("No NieR Automata saves there: look for the GameData or SlotData_0, SlotData_1... files (Switch or PC .dat format).", "Aucune sauvegarde de NieR Automata ici : cherchez les fichiers GameData ou SlotData_0, SlotData_1... (format Switch ou .dat PC).", "Dort sind keine Spielstände von NieR Automata: Suche die Dateien GameData oder SlotData_0, SlotData_1... (Switch- oder PC-Format .dat).", "Lì non ci sono salvataggi di NieR Automata: cerca i file GameData o SlotData_0, SlotData_1... (formato Switch o .dat del PC).", "Não há saves de NieR Automata aí: procure os arquivos GameData ou SlotData_0, SlotData_1... (formato do Switch ou .dat do PC).", "そこにNieR Automataのセーブデータはありません。GameDataまたはSlotData_0、SlotData_1...のファイルを探してください（Switch形式またはPCの.dat形式）。", "그곳에는 NieR Automata 저장 데이터가 없습니다. GameData 또는 SlotData_0, SlotData_1... 파일을 찾으세요(Switch 또는 PC .dat 형식).", "那里没有 NieR Automata 的存档：请查找 GameData 或 SlotData_0、SlotData_1... 文件（Switch 或 PC 的 .dat 格式）。", "那裡沒有 NieR Automata 的存檔：請尋找 GameData 或 SlotData_0、SlotData_1... 檔案（Switch 或 PC 的 .dat 格式）。");
        put("Not a keys file", "Ce n'est pas un fichier de clés", "Keine Schlüsseldatei", "Non è un file di chiavi", "Não é um arquivo de chaves", "キーのファイルではありません", "키 파일이 아닙니다", "不是密钥文件", "不是金鑰檔案");
        put("Not the right file", "Ce n'est pas le bon fichier", "Nicht die richtige Datei", "Non è il file giusto", "Não é o arquivo certo", "ファイルが違います", "올바른 파일이 아닙니다", "文件不正确", "檔案不正確");
        put("Off (harsher shadows)", "Désactivée (ombres plus dures)", "Aus (härtere Schatten)", "Disattivata (ombre più dure)", "Desativada (sombras mais duras)", "オフ（影が濃くなる）", "끔 (그림자가 더 진해짐)", "关（阴影更生硬）", "關（陰影更生硬）");
        put("On (change it in the settings menu during play)", "Activé (à changer dans le menu des réglages en jeu)", "An (im Einstellungsmenü während des Spiels änderbar)", "Attivato (si cambia nel menu delle impostazioni durante il gioco)", "Ativado (mude no menu de ajustes durante o jogo)", "オン（ゲーム中の設定メニューで変更可能）", "켬 (게임 중 설정 메뉴에서 변경 가능)", "开（可在游戏中的设置菜单更改）", "開（可在遊戲中的設定選單變更）");
        put("On (down to the minimum dynamic resolution)", "Activé (jusqu'à la résolution dynamique minimale)", "An (bis zur minimalen dynamischen Auflösung)", "Attivato (fino alla risoluzione dinamica minima)", "Ativado (até a resolução dinâmica mínima)", "オン（最低動的解像度まで）", "켬 (최소 동적 해상도까지)", "开（最低至最低动态分辨率）", "開（最低至最低動態解析度）");
        put("On (fewer copies, up to 192 MB more memory)", "Activé (moins de copies, jusqu'à 192 Mo de mémoire en plus)", "An (weniger Kopien, bis zu 192 MB mehr Speicher)", "Attivato (meno copie, fino a 192 MB di memoria in più)", "Ativado (menos cópias, até 192 MB a mais de memória)", "オン（コピー減、メモリ使用量は最大192 MB増）", "켬 (복사 감소, 메모리 최대 192 MB 추가 사용)", "开（减少复制，最多多用 192 MB 内存）", "開（減少複製，最多多用 192 MB 記憶體）");
        put("On (less work; something coming into view may show a few frames late)", "Activé (moins de travail ; ce qui entre dans le champ peut apparaître quelques images plus tard)", "An (weniger Arbeit; was ins Bild kommt, erscheint eventuell einige Bilder später)", "Attivato (meno lavoro; ciò che entra nell'inquadratura può apparire qualche fotogramma dopo)", "Ativado (menos trabalho; o que entra em cena pode aparecer alguns quadros depois)", "オン（負荷減。視界に入る物の表示が数フレーム遅れることあり）", "켬 (부하 감소, 시야에 들어오는 물체가 몇 프레임 늦게 보일 수 있음)", "开（负担更小；进入视野的物体可能晚几帧出现）", "開（負擔更小；進入視野的物體可能晚幾個畫格出現）");
        put("On (normal; each place has its own ambient light)", "Activée (normal ; chaque lieu a sa propre lumière ambiante)", "An (normal; jeder Ort hat sein eigenes Umgebungslicht)", "Attivata (normale; ogni luogo ha la propria luce ambientale)", "Ativada (normal; cada lugar tem a sua própria luz ambiente)", "オン（通常。場所ごとに固有の環境光）", "켬 (기본, 장소마다 고유한 주변광)", "开（正常；每个地点有自己的环境光）", "開（正常；每個地點有自己的環境光）");
        put("On (they reach the game a frame late)", "Activé (ils arrivent au jeu une image plus tard)", "An (sie erreichen das Spiel ein Bild später)", "Attivato (arrivano al gioco un fotogramma dopo)", "Ativado (chegam ao jogo um quadro depois)", "オン（ゲームに1フレーム遅れて届く）", "켬 (게임에 한 프레임 늦게 전달됨)", "开（晚一帧传给游戏）", "開（晚一個畫格傳給遊戲）");
        put("On, checked every fourth frame (less power; a change may show 3 frames late)", "Activé, vérifié toutes les quatre images (moins de consommation ; un changement peut apparaître 3 images plus tard)", "An, jedes vierte Bild geprüft (weniger Verbrauch; eine Änderung erscheint eventuell 3 Bilder später)", "Attivato, controllata ogni quattro fotogrammi (meno consumo; una modifica può apparire 3 fotogrammi dopo)", "Ativado, verificada a cada quatro quadros (menos consumo; uma mudança pode aparecer 3 quadros depois)", "オン、4フレームごとに確認（省電力。変化が3フレーム遅れることあり）", "켬, 4프레임마다 확인 (전력 절약, 변화가 3프레임 늦게 보일 수 있음)", "开，每四帧检查一次（更省电；变化可能晚 3 帧显示）", "開，每四個畫格檢查一次（更省電；變化可能晚 3 個畫格顯示）");
        put("On, in shadows too", "Activé, aussi dans les ombres", "An, auch in Schatten", "Attivato, anche nelle ombre", "Ativado, também nas sombras", "オン、影にも適用", "켬, 그림자에도 적용", "开，阴影中也启用", "開，陰影中也啟用");
        put("On, with the fastest core to itself", "Activé, avec le cœur le plus rapide pour lui seul", "An, mit dem schnellsten Kern für sich allein", "Attivato, con il core più veloce tutto per sé", "Ativado, com o núcleo mais rápido só para ele", "オン、最速コアを専有", "켬, 가장 빠른 코어를 전용으로 사용", "开，独占最快的核心", "開，獨占最快的核心");
        put("Opening the file…", "Ouverture du fichier…", "Datei wird geöffnet…", "Apertura del file…", "Abrindo o arquivo…", "ファイルを開いています…", "파일 여는 중…", "正在打开文件…", "正在開啟檔案…");
        put("Opening the game…", "Ouverture du jeu…", "Spiel wird geöffnet…", "Apertura del gioco…", "Abrindo o jogo…", "ゲームを開いています…", "게임 여는 중…", "正在打开游戏…", "正在開啟遊戲…");
        put("Part of it can't be read with your keys, so an update may be inside. See \"What's inside\".", "Une partie est illisible avec vos clés : une mise à jour s'y trouve peut-être. Voir « Contenu ».", "Ein Teil lässt sich mit deinen Schlüsseln nicht lesen, es könnte also ein Update enthalten sein. Siehe „Inhalt“.", "Una parte non si può leggere con le tue chiavi: potrebbe esserci un aggiornamento. Vedi «Contenuto».", "Uma parte não pode ser lida com as suas chaves: pode haver uma atualização dentro. Veja \"Conteúdo\".", "お持ちのキーでは一部を読み取れないため、更新データが含まれている可能性があります。「中身」をご覧ください。", "일부를 키로 읽을 수 없어 업데이트가 들어 있을 수 있습니다. \"내용\"을 확인하세요.", "有一部分无法用你的密钥读取，其中可能含有更新。请查看“内容”。", "有一部分無法用你的金鑰讀取，其中可能含有更新。請查看「內容」。");
        put("Pick a ZIP file or a folder with NieR Automata saves (the GameData and SlotData_0, SlotData_1... files, from Switch or PC .dat: converted automatically). Your current saves are copied aside first.", "Choisissez un fichier ZIP ou un dossier contenant des sauvegardes de NieR Automata (les fichiers GameData et SlotData_0, SlotData_1..., de la Switch ou .dat du PC : convertis automatiquement). Vos sauvegardes actuelles sont d'abord mises de côté.", "Wähle eine ZIP-Datei oder einen Ordner mit Spielständen von NieR Automata (die Dateien GameData und SlotData_0, SlotData_1..., von der Switch oder als .dat vom PC: wird automatisch umgewandelt). Deine jetzigen Spielstände werden vorher gesichert.", "Scegli un file ZIP o una cartella con i salvataggi di NieR Automata (i file GameData e SlotData_0, SlotData_1..., da Switch o .dat del PC: convertiti automaticamente). I salvataggi attuali vengono prima messi da parte.", "Escolha um arquivo ZIP ou uma pasta com saves de NieR Automata (os arquivos GameData e SlotData_0, SlotData_1..., do Switch ou .dat do PC: convertidos automaticamente). Os seus saves atuais são copiados à parte antes.", "NieR AutomataのセーブデータがあるZIPファイルまたはフォルダーを選んでください（GameDataとSlotData_0、SlotData_1...。Switch版、またはPC版の.dat：自動で変換されます）。現在のセーブデータは先に別の場所へコピーされます。", "NieR Automata 저장 데이터가 있는 ZIP 파일이나 폴더를 선택하세요(GameData와 SlotData_0, SlotData_1... 파일, Switch 또는 PC .dat: 자동 변환). 현재 저장 데이터는 먼저 따로 복사됩니다.", "请选择包含 NieR Automata 存档的 ZIP 文件或文件夹（GameData 和 SlotData_0、SlotData_1... 文件，来自 Switch 或 PC 的 .dat：自动转换）。会先备份你当前的存档。", "請選擇包含 NieR Automata 存檔的 ZIP 檔案或資料夾（GameData 和 SlotData_0、SlotData_1... 檔案，來自 Switch 或 PC 的 .dat：自動轉換）。會先備份你目前的存檔。");
        put("Prepare the game", "Préparer le jeu", "Spiel vorbereiten", "Prepara il gioco", "Preparar o jogo", "ゲームを準備", "게임 준비하기", "准备游戏", "準備遊戲");
        put("Preparing the game", "Préparation du jeu", "Spiel wird vorbereitet", "Preparazione del gioco", "Preparando o jogo", "ゲームを準備中", "게임 준비 중", "正在准备游戏", "正在準備遊戲");
        put("Ready to prepare: %s + %s. It writes the game with its update to Internal storage/%s and translates its shaders, once.", "Prêt à préparer : %s + %s. Le jeu et sa mise à jour sont écrits dans Stockage interne/%s et ses shaders sont traduits, une seule fois.", "Bereit zum Vorbereiten: %s + %s. Das Spiel wird mit seinem Update nach Interner Speicher/%s geschrieben und seine Shader werden übersetzt, nur einmal.", "Pronto da preparare: %s + %s. Scrive il gioco con il suo aggiornamento in Memoria interna/%s e traduce i suoi shader, una sola volta.", "Pronto para preparar: %s + %s. Grava o jogo com a atualização em Armazenamento interno/%s e traduz os shaders, uma única vez.", "準備できます：%s + %s。更新データを含むゲームを内部ストレージ/%sに書き込み、シェーダーを変換します（一度だけ）。", "준비 가능: %s + %s. 업데이트가 적용된 게임을 내부 저장소/%s에 쓰고 셰이더를 변환합니다(한 번만).", "可以开始准备：%s + %s。会将游戏及其更新写入 内部存储/%s 并转换着色器，只需一次。", "可以開始準備：%s + %s。會將遊戲及其更新寫入 內部儲存空間/%s 並轉換著色器，只需一次。");
        put("Reuse unchanged geometry (experimental)", "Réutiliser la géométrie inchangée (expérimental)", "Unveränderte Geometrie wiederverwenden (experimentell)", "Riutilizza la geometria invariata (sperimentale)", "Reutilizar a geometria sem mudanças (experimental)", "変化のないジオメトリを再利用（実験的）", "변하지 않은 지오메트리 재사용 (실험적)", "重用未改变的几何体（实验性）", "重複使用未變更的幾何體（實驗性）");
        put("Second screen map", "Carte du second écran", "Karte auf dem zweiten Bildschirm", "Mappa del secondo schermo", "Mapa da segunda tela", "2画面目のマップ", "보조 화면 지도", "第二屏幕地图", "第二螢幕地圖");
        put("Achievements and settings (Back opens their menu while you play)", "Succès et réglages (Retour ouvre leur menu pendant la partie)", "Erfolge und Einstellungen (Zurück öffnet beim Spielen ihr Menü)", "Obiettivi e impostazioni (Indietro apre il loro menu durante il gioco)", "Conquistas e ajustes (Voltar abre o menu deles durante o jogo)", "実績と設定（プレイ中に戻るボタンでメニューを開きます）", "업적과 설정 (플레이 중 뒤로 버튼으로 메뉴를 엽니다)", "成就和设置（游戏中按返回键打开其菜单）", "成就和設定（遊戲中按返回鍵開啟其選單）");
        put("Achievements", "Succès", "Erfolge", "Obiettivi", "Conquistas", "実績", "업적", "成就", "成就");
        put("Settings", "Réglages", "Einstellungen", "Impostazioni", "Ajustes", "設定", "설정", "设置", "設定");
        put("%d of %d earned", "%d sur %d obtenus", "%d von %d erreicht", "%d di %d ottenuti", "%d de %d obtidas", "%d / %d 達成", "%d / %d 달성", "已获得 %d / %d", "已獲得 %d / %d");
        put("Earned", "Obtenus", "Erreicht", "Ottenuti", "Obtidas", "達成済み", "달성", "已获得", "已獲得");
        put("Still to do", "À obtenir", "Noch offen", "Da ottenere", "A obter", "未達成", "미달성", "未获得", "未獲得");
        put("Hidden", "Cachés", "Versteckt", "Nascosti", "Ocultas", "非公開", "숨김", "隐藏", "隱藏");
        put("These give away the story.", "Ils révèlent l'histoire.", "Diese verraten die Handlung.", "Questi svelano la storia.", "Estas revelam a história.", "物語のネタバレを含みます。", "스토리 내용이 담겨 있습니다.", "这些会透露剧情。", "這些會透露劇情。");
        put("Earlier", "Plus tôt", "Früher", "In precedenza", "Antes", "以前", "이전", "更早", "更早");
        put("Achievement earned", "Succès obtenu", "Erfolg erreicht", "Obiettivo ottenuto", "Conquista obtida", "実績を達成", "업적 달성", "获得成就", "獲得成就");
        put("Achievements earned earlier", "Succès obtenus plus tôt", "Früher erreichte Erfolge", "Obiettivi ottenuti in precedenza", "Conquistas obtidas antes", "以前に達成した実績", "이전에 달성한 업적", "更早获得的成就", "更早獲得的成就");
        put("Share log file", "Partager le fichier journal", "Protokolldatei teilen", "Condividi il file di log", "Compartilhar o arquivo de log", "ログファイルを共有", "로그 파일 공유", "分享日志文件", "分享記錄檔");
        put("Show", "Voir", "Anzeigen", "Mostra", "Ver", "表示", "보기", "查看", "查看");
        put("Skip hidden objects (experimental)", "Ignorer les objets cachés (expérimental)", "Verdeckte Objekte überspringen (experimentell)", "Salta gli oggetti nascosti (sperimentale)", "Pular objetos ocultos (experimental)", "隠れた物を省略（実験的）", "가려진 물체 건너뛰기 (실험적)", "跳过被遮挡的物体（实验性）", "略過被遮擋的物體（實驗性）");
        put("Snapdragon GSR 1 (nearly as sharp; made for Adreno GPUs, normal there)", "Snapdragon GSR 1 (presque aussi net ; conçu pour les GPU Adreno, où c'est le réglage normal)", "Snapdragon GSR 1 (fast so scharf; für Adreno-GPUs gemacht und dort normal)", "Snapdragon GSR 1 (quasi altrettanto nitido; fatto per le GPU Adreno, dove è normale)", "Snapdragon GSR 1 (quase tão nítido; feito para GPUs Adreno, onde é o normal)", "Snapdragon GSR 1（ほぼ同じ鮮明さ。Adreno GPU向けで、そこでは標準）", "Snapdragon GSR 1 (거의 비슷하게 선명함, Adreno GPU용이며 해당 GPU의 기본값)", "Snapdragon GSR 1（几乎同样清晰；为 Adreno GPU 设计，在其上为默认）", "Snapdragon GSR 1（幾乎同樣清晰；為 Adreno GPU 設計，在其上為預設）");
        put("System driver restored", "Pilote du système rétabli", "Systemtreiber wiederhergestellt", "Driver di sistema ripristinato", "Driver do sistema restaurado", "システムのドライバーに戻しました", "시스템 드라이버로 되돌렸습니다", "已恢复系统驱动", "已還原系統驅動程式");
        put("That file has no keys (header_key). Choose your console's prod.keys.", "Ce fichier ne contient pas de clés (header_key). Choisissez le prod.keys de votre console.", "Diese Datei enthält keine Schlüssel (header_key). Wähle die prod.keys deiner Konsole.", "Quel file non contiene chiavi (header_key). Scegli il prod.keys della tua console.", "Esse arquivo não tem chaves (header_key). Escolha o prod.keys do seu console.", "そのファイルにはキー（header_key）がありません。お使いの本体のprod.keysを選んでください。", "그 파일에는 키(header_key)가 없습니다. 본인 콘솔의 prod.keys를 선택하세요.", "该文件没有密钥（header_key）。请选择你主机的 prod.keys。", "該檔案沒有金鑰（header_key）。請選擇你主機的 prod.keys。");
        put("The game closed with an error, so the launcher is shown this time.", "Le jeu s'est fermé à cause d'une erreur, le lanceur s'affiche donc cette fois.", "Das Spiel wurde durch einen Fehler beendet, deshalb erscheint diesmal der Launcher.", "Il gioco si è chiuso per un errore, quindi questa volta appare il launcher.", "O jogo fechou com um erro, por isso o launcher aparece desta vez.", "ゲームがエラーで終了したため、今回はランチャーを表示しています。", "게임이 오류로 종료되어 이번에는 런처를 표시합니다.", "游戏因错误关闭，因此这次显示启动器。", "遊戲因錯誤關閉，因此這次顯示啟動器。");
        put("The game could not be prepared: ", "Impossible de préparer le jeu : ", "Das Spiel konnte nicht vorbereitet werden: ", "Impossibile preparare il gioco: ", "Não foi possível preparar o jogo: ", "ゲームを準備できませんでした：", "게임을 준비할 수 없습니다: ", "无法准备游戏：", "無法準備遊戲：");
        put("The game's (softer)", "Celle du jeu (plus douce)", "Die des Spiels (weicher)", "Quello del gioco (più morbido)", "O do jogo (mais suave)", "ゲーム本来の方式（柔らかめ）", "게임 기본 방식 (더 부드러움)", "游戏自带（更柔和）", "遊戲內建（更柔和）");
        put("The last start did not get into the game, so the launcher is shown this time.", "Le dernier démarrage n'est pas arrivé jusqu'au jeu, le lanceur s'affiche donc cette fois.", "Der letzte Start kam nicht bis ins Spiel, deshalb erscheint diesmal der Launcher.", "L'ultimo avvio non è arrivato al gioco, quindi questa volta appare il launcher.", "O último início não chegou ao jogo, por isso o launcher aparece desta vez.", "前回はゲームが始まらなかったため、今回はランチャーを表示しています。", "지난번 시작이 게임까지 이어지지 않아 이번에는 런처를 표시합니다.", "上次启动未能进入游戏，因此这次显示启动器。", "上次啟動未能進入遊戲，因此這次顯示啟動器。");
        put("This is needed only once. Keep the app open until it ends: it writes the game with its update (about 12 GB) and translates its shaders, a few minutes.", "À faire une seule fois. Gardez l'application ouverte jusqu'à la fin : elle écrit le jeu avec sa mise à jour (environ 12 Go) et traduit ses shaders, en quelques minutes.", "Das ist nur einmal nötig. Lass die App bis zum Ende geöffnet: Sie schreibt das Spiel mit seinem Update (etwa 12 GB) und übersetzt seine Shader, das dauert ein paar Minuten.", "Serve solo una volta. Tieni aperta l'app fino alla fine: scrive il gioco con il suo aggiornamento (circa 12 GB) e traduce i suoi shader, in qualche minuto.", "Só é preciso uma vez. Mantenha o app aberto até terminar: ele grava o jogo com a atualização (cerca de 12 GB) e traduz os shaders, em alguns minutos.", "必要なのは一度だけです。終わるまでアプリを開いたままにしてください。更新データを含むゲーム（約12 GB）を書き込み、シェーダーを変換します。数分かかります。", "한 번만 하면 됩니다. 끝날 때까지 앱을 열어 두세요. 업데이트가 적용된 게임(약 12 GB)을 쓰고 셰이더를 변환하며, 몇 분 걸립니다.", "只需进行一次。完成前请保持应用打开：会写入游戏及其更新（约 12 GB）并转换着色器，需要几分钟。", "只需進行一次。完成前請保持應用程式開啟：會寫入遊戲及其更新（約 12 GB）並轉換著色器，需要幾分鐘。");
        put("Translating the shaders (%d of %d)…", "Traduction des shaders (%d sur %d)…", "Shader werden übersetzt (%d von %d)…", "Traduzione degli shader (%d di %d)…", "Traduzindo os shaders (%d de %d)…", "シェーダーを変換中（%d / %d）…", "셰이더 변환 중(%d / %d)…", "正在转换着色器（%d / %d）…", "正在轉換著色器（%d / %d）…");
        put("Unpacking your compressed dump (%d of %d MB)…", "Décompression de votre copie (%d sur %d Mo)…", "Deine komprimierte Kopie wird entpackt (%d von %d MB)…", "Decompressione della tua copia (%d di %d MB)…", "Descompactando a sua cópia (%d de %d MB)…", "圧縮された吸い出しデータを展開中（%d / %d MB）…", "압축된 덤프 푸는 중(%d / %d MB)…", "正在解压你的压缩转储（%d / %d MB）…", "正在解壓縮你的壓縮轉儲（%d / %d MB）…");
        put("Update 1.0.3 (.nsp / .nsz)", "Mise à jour 1.0.3 (.nsp / .nsz)", "Update 1.0.3 (.nsp / .nsz)", "Aggiornamento 1.0.3 (.nsp / .nsz)", "Atualização 1.0.3 (.nsp / .nsz)", "更新データ1.0.3 (.nsp / .nsz)", "업데이트 1.0.3 (.nsp / .nsz)", "更新 1.0.3 (.nsp / .nsz)", "更新 1.0.3 (.nsp / .nsz)");
        put("Visible", "Visibles", "Sichtbar", "Visibili", "Visíveis", "表示", "표시", "显示", "顯示");
        put("Warning: these parts do not match the original, so it may not work: ", "Attention : ces parties diffèrent de l'original, le jeu pourrait ne pas fonctionner : ", "Achtung: Diese Teile weichen vom Original ab, es funktioniert also eventuell nicht: ", "Attenzione: queste parti non corrispondono all'originale, quindi potrebbe non funzionare: ", "Atenção: estas partes não correspondem ao original, então pode não funcionar: ", "注意：次の部分が元のデータと一致しないため、動作しない可能性があります：", "주의: 다음 부분이 원본과 일치하지 않아 작동하지 않을 수 있습니다: ", "警告：以下部分与原版不一致，可能无法运行：", "警告：以下部分與原版不一致，可能無法執行：");
        put("What's inside", "Contenu", "Inhalt", "Contenuto", "Conteúdo", "中身", "내용", "内容", "內容");
        put("What's inside your files", "Contenu de vos fichiers", "Inhalt deiner Dateien", "Contenuto dei tuoi file", "Conteúdo dos seus arquivos", "ファイルの中身", "파일 내용", "文件的内容", "檔案的內容");
        put("Writing the game with its update (%d of %d MB)…", "Écriture du jeu avec sa mise à jour (%d sur %d Mo)…", "Spiel wird mit seinem Update geschrieben (%d von %d MB)…", "Scrittura del gioco con il suo aggiornamento (%d di %d MB)…", "Gravando o jogo com a atualização (%d de %d MB)…", "更新データを含むゲームを書き込み中（%d / %d MB）…", "업데이트가 적용된 게임 쓰는 중(%d / %d MB)…", "正在写入游戏及其更新（%d / %d MB）…", "正在寫入遊戲及其更新（%d / %d MB）…");
        put("Your prod.keys (and title.keys, if your dump needs it) is missing.", "Il manque votre prod.keys (et title.keys, si votre copie en a besoin).", "Deine prod.keys (und title.keys, falls deine Kopie sie braucht) fehlt.", "Manca il tuo prod.keys (e title.keys, se la tua copia lo richiede).", "Falta o seu prod.keys (e o title.keys, se a sua cópia precisar).", "prod.keys（吸い出しデータに必要ならtitle.keysも）がありません。", "prod.keys(덤프에 필요하면 title.keys도)가 없습니다.", "缺少你的 prod.keys（如果你的转储需要，还有 title.keys）。", "缺少你的 prod.keys（如果你的轉儲需要，還有 title.keys）。");
        put("update (inside)", "mise à jour (incluse)", "Update (enthalten)", "aggiornamento (incluso)", "atualização (dentro)", "更新データ（同梱）", "업데이트 (포함됨)", "更新（已包含）", "更新（已包含）");
        put("update 1.0.3 (inside)", "mise à jour 1.0.3 (incluse)", "Update 1.0.3 (enthalten)", "aggiornamento 1.0.3 (incluso)", "atualização 1.0.3 (dentro)", "更新データ1.0.3（同梱）", "업데이트 1.0.3 (포함됨)", "更新 1.0.3（已包含）", "更新 1.0.3（已包含）");
        // The second screen
        put("MAP", "CARTE", "KARTE", "MAPPA", "MAPA", "マップ", "지도", "地图", "地圖");
        put("QUESTS", "QUÊTES", "AUFTRÄGE", "MISSIONI", "MISSÕES", "クエスト", "퀘스트", "任务", "任務");
        put("ITEMS", "OBJETS", "OBJEKTE", "OGGETTI", "ITENS", "アイテム", "아이템", "道具", "道具");
        put("WEAPONS", "ARMES", "WAFFEN", "ARMI", "ARMAS", "武器", "무기", "武器", "武器");
        put("SKILLS", "TALENTS", "SKILLS", "ABILITÀ", "HABILIDADES", "スキル", "스킬", "技能", "技能");
        put("ALL", "TOUT", "ALLE", "TUTTI", "TUDO", "すべて", "전체", "全部", "全部");
        put("RESTORE", "SOINS", "HEILUNG", "CURA", "CURA", "回復", "회복", "恢复", "恢復");
        put("ENHANCE", "RENFORT", "STÄRKUNG", "BONUS", "REFORÇO", "強化", "강화", "强化", "強化");
        put("SUPPORT", "SOUTIEN", "SUPPORT", "SUPPORTO", "APOIO", "補助", "보조", "辅助", "輔助");
        put("MATERIAL", "MATÉRIAUX", "MATERIAL", "MATERIALI", "MATERIAIS", "素材", "소재", "素材", "素材");
        put("KEY ITEMS", "OBJETS CLÉS", "SCHLÜSSEL", "CHIAVE", "CHAVE", "重要", "중요", "重要", "重要");
        put("FISH", "POISSONS", "FISCHE", "PESCI", "PEIXES", "魚", "물고기", "鱼类", "魚類");
        put("OTHER", "AUTRES", "ANDERE", "ALTRO", "OUTROS", "その他", "기타", "其他", "其他");
        put("Active Quests", "Quêtes en cours", "Aktive Aufträge", "Missioni attive", "Missões ativas", "進行中", "진행 중", "进行中", "進行中");
        put("All Quests", "Toutes les quêtes", "Alle Aufträge", "Tutte le missioni", "Todas as missões", "すべて", "전체", "全部", "全部");
        put("Cleared Quests", "Quêtes terminées", "Erledigte Aufträge", "Missioni completate", "Missões concluídas", "クリア済み", "완료", "已完成", "已完成");
        put("Pod Programs", "Programmes de pod", "Pod-Programme", "Programmi pod", "Programas de pod", "ポッドプログラム", "포드 프로그램", "辅助机程序", "輔助機程式");
        put("Chip Set %s", "Puces %s", "Chip-Set %s", "Set chip %s", "Chips %s", "チップ%s", "칩 %s", "芯片组 %s", "晶片組 %s");
        put("%s (in use)", "%s (actif)", "%s (aktiv)", "%s (in uso)", "%s (em uso)", "%s（使用中）", "%s (사용 중)", "%s（使用中）", "%s（使用中）");
        put("POD", "POD", "POD", "POD", "POD", "ポッド", "포드", "辅助机", "輔助機");
        put("WEAPON", "ARME", "WAFFE", "ARMA", "ARMA", "武器", "무기", "武器", "武器");
        put("ITEM", "OBJET", "OBJEKT", "OGGETTO", "ITEM", "アイテム", "아이템", "道具", "道具");
        put("MARKED IN THE LOG: %d", "NOTÉ DANS LE JOURNAL : %d", "IM PROTOKOLL MARKIERT: %d", "SEGNATO NEL LOG: %d", "MARCADO NO LOG: %d", "ログに記録しました：%d", "로그에 표시함: %d", "已在日志中标记：%d", "已在記錄中標記：%d");
        put("NOT MARKED: THERE IS NO LOG", "NON NOTÉ : AUCUN JOURNAL", "NICHT MARKIERT: KEIN PROTOKOLL", "NON SEGNATO: NESSUN LOG", "NÃO MARCADO: NÃO HÁ LOG", "記録できません：ログがありません", "표시하지 못함: 로그가 없음", "未标记：没有日志", "未標記：沒有記錄");
        put("Quest %s", "Quête %s", "Auftrag %s", "Missione %s", "Missão %s", "クエスト%s", "퀘스트 %s", "任务 %s", "任務 %s");
        put("Pod %s", "Pod %s", "Pod %s", "Pod %s", "Pod %s", "ポッド%s", "포드 %s", "辅助机 %s", "輔助機 %s");
        put("Weapon %s", "Arme %s", "Waffe %s", "Arma %s", "Arma %s", "武器%s", "무기 %s", "武器 %s", "武器 %s");
        put("Program %s", "Programme %s", "Programm %s", "Programma %s", "Programa %s", "プログラム%s", "프로그램 %s", "程序 %s", "程式 %s");
        put("Chip %s", "Puce %s", "Chip %s", "Chip %s", "Chip %s", "チップ%s", "칩 %s", "芯片 %s", "晶片 %s");
        put("Item %s", "Objet %s", "Objekt %s", "Oggetto %s", "Item %s", "アイテム%s", "아이템 %s", "道具 %s", "道具 %s");
        put("Bare Fists", "Mains nues", "Bloße Fäuste", "Mani nude", "Mãos nuas", "素手", "맨손", "空手", "空手");
        put("Use this chip set", "Utiliser ce set de puces", "Dieses Chip-Set verwenden", "Usa questo set di chip", "Usar este set de chips", "このチップセットを使う", "이 칩 세트 사용", "使用此芯片组", "使用此晶片組");
        put("Controller input taken from the game: %d", "Actions de manette prises au jeu : %d", "Dem Spiel entgangene Controller-Eingaben: %d", "Input del controller sottratti al gioco: %d", "Comandos do controle tirados do jogo: %d", "ゲームに届かなかったコントローラー入力：%d", "게임에 전달되지 않은 컨트롤러 입력: %d", "未传到游戏的手柄输入：%d", "未傳到遊戲的控制器輸入：%d");
        put("Tap a slot to change it", "Touchez un emplacement pour le changer", "Zum Ändern einen Platz antippen", "Tocca uno slot per cambiarlo", "Toque em um espaço para mudá-lo", "変更するスロットをタップ", "바꿀 슬롯을 누르세요", "点按要更改的栏位", "點按要變更的欄位");
        put("Now tap a weapon", "Touchez maintenant une arme", "Jetzt eine Waffe antippen", "Ora tocca un'arma", "Agora toque em uma arma", "武器をタップ", "이제 무기를 누르세요", "现在点按一把武器", "現在點按一把武器");
        put("Tap a pod to change it", "Touchez un pod pour le changer", "Zum Ändern einen Pod antippen", "Tocca un pod per cambiarlo", "Toque em um pod para mudá-lo", "変更するポッドをタップ", "바꿀 포드를 누르세요", "点按要更改的辅助机", "點按要變更的輔助機");
        put("Now tap a program", "Touchez maintenant un programme", "Jetzt ein Programm antippen", "Ora tocca un programma", "Agora toque em um programa", "プログラムをタップ", "이제 프로그램을 누르세요", "现在点按一个程序", "現在點按一個程式");
        put("No items", "Aucun objet", "Keine Objekte", "Nessun oggetto", "Sem itens", "アイテムなし", "아이템 없음", "没有道具", "沒有道具");
        put("%s left", "Reste : %s", "Noch %s", "Rimasti: %s", "Restam: %s", "残り%s", "%s개 남음", "剩余 %s", "剩餘 %s");
        put("Set %d", "Set %d", "Set %d", "Set %d", "Set %d", "セット%d", "세트 %d", "套装 %d", "套裝 %d");
        put("Pod program", "Programme du pod", "Pod-Programm", "Programma del pod", "Programa do pod", "ポッドプログラム", "포드 프로그램", "辅助机程序", "輔助機程式");
        put("Weapon set", "Set d'armes", "Waffenset", "Set di armi", "Set de armas", "武器セット", "무기 세트", "武器套装", "武器套裝");
        put("Item on this button", "Objet de ce bouton", "Objekt auf dieser Taste", "Oggetto di questo pulsante", "Item deste botão", "このボタンのアイテム", "이 버튼의 아이템", "此按钮的道具", "此按鈕的道具");
        put("Tap a pod, then its program", "Touchez un pod, puis son programme", "Erst einen Pod, dann sein Programm antippen", "Tocca un pod, poi il suo programma", "Toque em um pod e depois no programa", "ポッド、プログラムの順にタップ", "포드를 누른 뒤 프로그램을 누르세요", "先点按辅助机，再点按程序", "先點按輔助機，再點按程式");
        put("Tap one to switch to it", "Touchez pour l'utiliser", "Zum Wechseln antippen", "Tocca per usarlo", "Toque para usar", "タップで切り替え", "눌러서 바꾸기", "点按即可切换", "點按即可切換");
        put("Tap one to put it on the button", "Touchez pour le mettre sur le bouton", "Antippen, um es auf die Taste zu legen", "Tocca per metterlo sul pulsante", "Toque para colocar no botão", "タップでボタンに登録", "눌러서 버튼에 등록", "点按即可放到按钮上", "點按即可放到按鈕上");
        put("No items to use.", "Aucun objet à utiliser.", "Keine Objekte zum Benutzen.", "Nessun oggetto da usare.", "Nenhum item para usar.", "使えるアイテムがありません。", "사용할 아이템이 없습니다.", "没有可用的道具。", "沒有可用的道具。");
        put("Your quests will be shown here once a save is loaded. This can take a minute.", "Vos quêtes s'afficheront ici une fois une sauvegarde chargée. Cela peut prendre une minute.", "Deine Aufträge erscheinen hier, sobald ein Spielstand geladen ist. Das kann eine Minute dauern.", "Le tue missioni appariranno qui quando avrai caricato un salvataggio. Può volerci un minuto.", "Suas missões aparecerão aqui quando um jogo salvo for carregado. Pode levar um minuto.", "セーブデータをロードすると、ここにクエストが表示されます。1分ほどかかることがあります。", "저장 데이터를 불러오면 여기에 퀘스트가 표시됩니다. 1분 정도 걸릴 수 있습니다.", "载入存档后，这里会显示你的任务。可能需要一分钟。", "載入存檔後，這裡會顯示你的任務。可能需要一分鐘。");
        put("Your items will be shown here once a save is loaded. This can take a minute.", "Vos objets s'afficheront ici une fois une sauvegarde chargée. Cela peut prendre une minute.", "Deine Objekte erscheinen hier, sobald ein Spielstand geladen ist. Das kann eine Minute dauern.", "I tuoi oggetti appariranno qui quando avrai caricato un salvataggio. Può volerci un minuto.", "Seus itens aparecerão aqui quando um jogo salvo for carregado. Pode levar um minuto.", "セーブデータをロードすると、ここにアイテムが表示されます。1分ほどかかることがあります。", "저장 데이터를 불러오면 여기에 아이템이 표시됩니다. 1분 정도 걸릴 수 있습니다.", "载入存档后，这里会显示你的道具。可能需要一分钟。", "載入存檔後，這裡會顯示你的道具。可能需要一分鐘。");
        put("Your weapons will be shown here once a save is loaded. This can take a minute.", "Vos armes s'afficheront ici une fois une sauvegarde chargée. Cela peut prendre une minute.", "Deine Waffen erscheinen hier, sobald ein Spielstand geladen ist. Das kann eine Minute dauern.", "Le tue armi appariranno qui quando avrai caricato un salvataggio. Può volerci un minuto.", "Suas armas aparecerão aqui quando um jogo salvo for carregado. Pode levar um minuto.", "セーブデータをロードすると、ここに武器が表示されます。1分ほどかかることがあります。", "저장 데이터를 불러오면 여기에 무기가 표시됩니다. 1분 정도 걸릴 수 있습니다.", "载入存档后，这里会显示你的武器。可能需要一分钟。", "載入存檔後，這裡會顯示你的武器。可能需要一分鐘。");
        put("Your pod programs and chips will be shown here once a save is loaded. This can take a minute.", "Vos programmes de pod et vos puces s'afficheront ici une fois une sauvegarde chargée. Cela peut prendre une minute.", "Deine Pod-Programme und Chips erscheinen hier, sobald ein Spielstand geladen ist. Das kann eine Minute dauern.", "I tuoi programmi pod e i chip appariranno qui quando avrai caricato un salvataggio. Può volerci un minuto.", "Seus programas de pod e chips aparecerão aqui quando um jogo salvo for carregado. Pode levar um minuto.", "セーブデータをロードすると、ここにポッドプログラムとチップが表示されます。1分ほどかかることがあります。", "저장 데이터를 불러오면 여기에 포드 프로그램과 칩이 표시됩니다. 1분 정도 걸릴 수 있습니다.", "载入存档后，这里会显示你的辅助机程序和芯片。可能需要一分钟。", "載入存檔後，這裡會顯示你的輔助機程式和晶片。可能需要一分鐘。");
        put("No quests yet.", "Aucune quête pour l'instant.", "Noch keine Aufträge.", "Ancora nessuna missione.", "Nenhuma missão ainda.", "クエストはまだありません。", "아직 퀘스트가 없습니다.", "还没有任务。", "還沒有任務。");
        put("No weapons yet.", "Aucune arme pour l'instant.", "Noch keine Waffen.", "Ancora nessuna arma.", "Nenhuma arma ainda.", "武器はまだありません。", "아직 무기가 없습니다.", "还没有武器。", "還沒有武器。");
        put("No programs yet.", "Aucun programme pour l'instant.", "Noch keine Programme.", "Ancora nessun programma.", "Nenhum programa ainda.", "プログラムはまだありません。", "아직 프로그램이 없습니다.", "还没有程序。", "還沒有程式。");
        put("Nothing here.", "Rien ici.", "Hier ist nichts.", "Non c'è niente qui.", "Nada aqui.", "何もありません。", "아무것도 없습니다.", "这里什么都没有。", "這裡什麼都沒有。");
        put("This set is empty.", "Ce set est vide.", "Dieses Set ist leer.", "Questo set è vuoto.", "Este set está vazio.", "このセットは空です。", "이 세트는 비어 있습니다.", "此组为空。", "此組為空。");
        put("TAP AGAIN TO USE", "RETOUCHER POUR UTILISER", "ZUM BENUTZEN NOCHMAL ANTIPPEN", "TOCCA DI NUOVO PER USARE", "TOQUE DE NOVO PARA USAR", "もう一度タップで使用", "한 번 더 눌러 사용", "再次点按以使用", "再次點按以使用");
        put("Lv. %s", "Niv. %s", "Lv. %s", "Liv. %s", "Nv. %s", "Lv. %s", "Lv. %s", "Lv. %s", "Lv. %s");
        put("Cost %s", "Coût %s", "Kosten %s", "Costo %s", "Custo %s", "コスト %s", "비용 %s", "消耗 %s", "消耗 %s");
        put("Weapon Set %d", "Set d'armes %d", "Waffenset %d", "Set di armi %d", "Set de armas %d", "武器セット%d", "무기 세트 %d", "武器套装 %d", "武器套裝 %d");
        put("IN USE", "ACTIF", "AKTIV", "IN USO", "EM USO", "使用中", "사용 중", "使用中", "使用中");
        put("TAP TO USE", "UTILISER", "ANTIPPEN", "USA", "USAR", "タップで使用", "눌러서 사용", "点按使用", "點按使用");
        put("TAP", "TOUCHER", "ANTIPPEN", "TOCCA", "TOCAR", "タップ", "누르기", "点按", "點按");
        put("EQUIPPED", "ÉQUIPÉE", "ANGELEGT", "EQUIPAGGIATA", "EQUIPADA", "装備中", "장착 중", "已装备", "已裝備");
        put("Light", "Légère", "Leicht", "Leggero", "Leve", "弱攻撃", "약공격", "轻攻击", "輕攻擊");
        put("Heavy", "Lourde", "Schwer", "Pesante", "Pesado", "強攻撃", "강공격", "重攻击", "重攻擊");
        put("Used: %s", "Utilisé : %s", "Benutzt: %s", "Usato: %s", "Usado: %s", "使用しました：%s", "사용함: %s", "已使用：%s", "已使用：%s");
        put("It cannot be changed right now", "Impossible de changer pour l'instant", "Kann gerade nicht geändert werden", "Ora non si può cambiare", "Não dá para mudar agora", "今は変更できません", "지금은 바꿀 수 없습니다", "现在无法更改", "現在無法變更");
        put("It cannot be used right now", "Impossible à utiliser pour l'instant", "Kann gerade nicht benutzt werden", "Ora non si può usare", "Não dá para usar agora", "今は使用できません", "지금은 사용할 수 없습니다", "现在无法使用", "現在無法使用");
        put("Close the game's menu first", "Fermez d'abord le menu du jeu", "Schließ zuerst das Menü des Spiels", "Chiudi prima il menu del gioco", "Feche antes o menu do jogo", "先にゲームのメニューを閉じてください", "먼저 게임 메뉴를 닫으세요", "请先关闭游戏菜单", "請先關閉遊戲選單");
        put("Looking for your items", "Recherche de vos objets", "Deine Objekte werden gesucht", "Ricerca dei tuoi oggetti", "Procurando seus itens", "アイテムを探しています", "아이템을 찾는 중", "正在查找你的道具", "正在尋找你的道具");
        put("No items found. Load a save first", "Aucun objet. Chargez d'abord une sauvegarde", "Keine Objekte. Lade zuerst einen Spielstand", "Nessun oggetto. Carica prima un salvataggio", "Nenhum item. Carregue antes um jogo salvo", "アイテムがありません。先にセーブデータをロードしてください", "아이템이 없습니다. 먼저 저장 데이터를 불러오세요", "没有找到道具。请先载入存档", "沒有找到道具。請先載入存檔");
        put("Your marker", "Votre repère", "Deine Markierung", "Il tuo segnaposto", "Seu marcador", "自分のマーカー", "내 마커", "你的标记", "你的標記");
        put("Hold a finger on it to remove it.", "Maintenez le doigt dessus pour le retirer.", "Zum Entfernen den Finger darauf halten.", "Tieni il dito premuto per rimuoverlo.", "Mantenha o dedo sobre ele para removê-lo.", "長押しで削除します。", "길게 누르면 제거됩니다.", "长按即可移除。", "長按即可移除。");
        put("Main story", "Histoire principale", "Hauptgeschichte", "Storia principale", "História principal", "メインストーリー", "메인 스토리", "主线剧情", "主線劇情");
        put("Quest", "Quête", "Auftrag", "Missione", "Missão", "クエスト", "퀘스트", "任务", "任務");
        // What each achievement asks for (Achievements.java). SPOILERS, as there
        put("Wake up in the Bunker.", "Réveillez-vous dans le Bunker.", "Wache im Bunker auf.", "Svegliati nel Bunker.", "Acorde no Bunker.", "バンカーで目覚める。", "벙커에서 깨어나세요.", "在地堡中醒来。", "在地堡中醒來。");
        put("Reach the city ruins.", "Atteignez les ruines de la ville.", "Erreiche die Stadtruinen.", "Raggiungi le rovine della città.", "Chegue às ruínas da cidade.", "廃墟都市に到着する。", "폐허 도시에 도착하세요.", "到达废墟都市。", "抵達廢墟都市。");
        put("Finish the desert.", "Terminez la zone du désert.", "Schließe die Wüste ab.", "Completa la zona del deserto.", "Conclua a área do deserto.", "砂漠地帯をクリアする。", "사막 지역을 완료하세요.", "完成沙漠地带。", "完成沙漠地帶。");
        put("Finish the amusement park.", "Terminez le parc d'attractions.", "Schließe den Freizeitpark ab.", "Completa il parco divertimenti.", "Conclua o parque de diversões.", "遊園地をクリアする。", "유원지를 완료하세요.", "完成游乐园。", "完成遊樂園。");
        put("Finish the alien ship.", "Terminez le vaisseau extraterrestre.", "Schließe das Alienschiff ab.", "Completa l'astronave aliena.", "Conclua a nave alienígena.", "エイリアンシップをクリアする。", "외계인 우주선을 완료하세요.", "完成外星人飞船。", "完成外星人飛船。");
        put("Finish the forest castle.", "Terminez le château de la forêt.", "Schließe das Waldschloss ab.", "Completa il castello nella foresta.", "Conclua o castelo da floresta.", "森の城をクリアする。", "숲의 성을 완료하세요.", "完成森林城堡。", "完成森林城堡。");
        put("Finish the flooded city.", "Terminez la ville inondée.", "Schließe die überflutete Stadt ab.", "Completa la città allagata.", "Conclua a cidade inundada.", "水没都市をクリアする。", "수몰 도시를 완료하세요.", "完成水没都市。", "完成水沒都市。");
        put("Finish the copied city.", "Terminez la ville copiée.", "Schließe die kopierte Stadt ab.", "Completa la città copiata.", "Conclua a cidade copiada.", "複製された街をクリアする。", "복제된 도시를 완료하세요.", "完成复制的城市。", "完成複製的城市。");
        put("Finish the abandoned factory.", "Terminez l'usine abandonnée.", "Schließe die verlassene Fabrik ab.", "Completa la fabbrica abbandonata.", "Conclua a fábrica abandonada.", "廃工場をクリアする。", "폐공장을 완료하세요.", "完成废弃工厂。", "完成廢棄工廠。");
        put("Reach ending A.", "Obtenez la fin A.", "Erreiche Ende A.", "Raggiungi il finale A.", "Alcance o final A.", "Aエンドに到達する。", "A 엔딩을 보세요.", "达成结局A。", "達成結局A。");
        put("Reach ending B.", "Obtenez la fin B.", "Erreiche Ende B.", "Raggiungi il finale B.", "Alcance o final B.", "Bエンドに到達する。", "B 엔딩을 보세요.", "达成结局B。", "達成結局B。");
        put("Follow the story after ending B.", "Poursuivez l'histoire après la fin B.", "Folge der Geschichte nach Ende B.", "Prosegui la storia dopo il finale B.", "Siga a história depois do final B.", "Bエンドの後の物語を進める。", "B 엔딩 이후의 이야기를 진행하세요.", "推进结局B之后的剧情。", "推進結局B之後的劇情。");
        put("Play as A2 for the first time.", "Jouez avec A2 pour la première fois.", "Spiele zum ersten Mal als A2.", "Gioca con A2 per la prima volta.", "Jogue com A2 pela primeira vez.", "初めてA2を操作する。", "처음으로 A2로 플레이하세요.", "首次操作A2。", "首次操作A2。");
        put("Grant Pascal's last request.", "Exaucez la dernière demande de Pascal.", "Erfülle Pascals letzte Bitte.", "Esaudisci l'ultima richiesta di Pascal.", "Atenda ao último pedido de Pascal.", "パスカルの最後の願いを聞き入れる。", "파스칼의 마지막 부탁을 들어주세요.", "满足帕斯卡的最后请求。", "滿足帕斯卡的最後請求。");
        put("Stop all the resource units.", "Arrêtez toutes les unités de ressources.", "Halte alle Ressourceneinheiten auf.", "Ferma tutte le unità di risorse.", "Pare todas as unidades de recursos.", "すべての資源回収ユニットを止める。", "모든 자원 회수 유닛을 멈추세요.", "停止所有资源回收单元。", "停止所有資源回收單元。");
        put("Be with Devola and Popola at the end.", "Restez avec Devola et Popola jusqu'à la fin.", "Sei am Ende bei Devola und Popola.", "Resta con Devola e Popola fino alla fine.", "Fique com Devola e Popola até o fim.", "デボルとポポルの最期に立ち会う。", "데볼과 포폴의 마지막을 함께하세요.", "陪伴Devola和Popola到最后。", "陪伴Devola和Popola到最後。");
        put("Reach 9S's ending.", "Obtenez la fin de 9S.", "Erreiche das Ende von 9S.", "Raggiungi il finale di 9S.", "Alcance o final de 9S.", "9Sのエンディングに到達する。", "9S의 엔딩을 보세요.", "达成9S的结局。", "達成9S的結局。");
        put("Reach A2's ending.", "Obtenez la fin d'A2.", "Erreiche das Ende von A2.", "Raggiungi il finale di A2.", "Alcance o final de A2.", "A2のエンディングに到達する。", "A2의 엔딩을 보세요.", "达成A2的结局。", "達成A2的結局。");
        put("See the final credits.", "Regardez le générique final.", "Sieh dir den letzten Abspann an.", "Guarda i titoli di coda finali.", "Veja os créditos finais.", "最後のスタッフロールを見る。", "마지막 크레딧을 보세요.", "观看最终的制作人员名单。", "觀看最終的製作人員名單。");
        put("Have your body collected.", "Faites récupérer votre corps.", "Lass deinen Körper bergen.", "Fai recuperare il tuo corpo.", "Faça com que recolham seu corpo.", "自分の義体を回収してもらう。", "자신의 의체가 회수되게 하세요.", "让自己的躯体被回收。", "讓自己的軀體被回收。");
        put("Have 100 bodies collected.", "Faites récupérer 100 corps.", "Lass 100 Körper bergen.", "Fai recuperare 100 corpi.", "Faça com que 100 corpos sejam recolhidos.", "義体を100体回収してもらう。", "의체 100구가 회수되게 하세요.", "让100具躯体被回收。", "讓100具軀體被回收。");
        put("Complete a side quest.", "Terminez une quête secondaire.", "Schließe einen Nebenauftrag ab.", "Completa una missione secondaria.", "Conclua uma missão secundária.", "サブクエストを1つクリアする。", "서브 퀘스트를 하나 완료하세요.", "完成一个支线任务。", "完成一個支線任務。");
        put("Complete 80% of the side quests.", "Terminez 80 % des quêtes secondaires.", "Schließe 80 % der Nebenaufträge ab.", "Completa l'80% delle missioni secondarie.", "Conclua 80% das missões secundárias.", "サブクエストを80%クリアする。", "서브 퀘스트를 80% 완료하세요.", "完成80%的支线任务。", "完成80%的支線任務。");
        put("Find 80% of the archives.", "Trouvez 80 % des archives.", "Finde 80 % der Archive.", "Trova l'80% degli archivi.", "Encontre 80% dos arquivos.", "アーカイブを80%見つける。", "기록을 80% 찾으세요.", "找到80%的档案。", "找到80%的檔案。");
        put("Unlock 80% of the unit data.", "Débloquez 80 % des données d'unités.", "Schalte 80 % der Einheitendaten frei.", "Sblocca l'80% dei dati sulle unità.", "Desbloqueie 80% dos dados de unidades.", "ユニットデータを80%解放する。", "유닛 데이터를 80% 해제하세요.", "解锁80%的单位数据。", "解鎖80%的單位資料。");
        put("Collect 80% of the plug-in chips.", "Réunissez 80 % des puces.", "Sammle 80 % der Plug-in-Chips.", "Raccogli l'80% dei chip.", "Reúna 80% dos chips.", "プラグイン・チップを80%集める。", "플러그인 칩을 80% 모으세요.", "收集80%的插件芯片。", "收集80%的外掛晶片。");
        put("Get all the pod programs.", "Obtenez tous les programmes de pod.", "Erhalte alle Pod-Programme.", "Ottieni tutti i programmi pod.", "Obtenha todos os programas de pod.", "ポッドプログラムをすべて入手する。", "포드 프로그램을 모두 얻으세요.", "获得所有辅助机程序。", "獲得所有輔助機程式。");
        put("Upgrade a weapon to its highest level.", "Améliorez une arme au niveau maximal.", "Verbessere eine Waffe auf die höchste Stufe.", "Potenzia un'arma al livello massimo.", "Melhore uma arma até o nível máximo.", "武器を1つ最大レベルまで強化する。", "무기 하나를 최고 레벨까지 강화하세요.", "将一把武器强化到最高等级。", "將一把武器強化到最高等級。");
        put("Upgrade all weapons to their highest level.", "Améliorez toutes les armes au niveau maximal.", "Verbessere alle Waffen auf die höchste Stufe.", "Potenzia tutte le armi al livello massimo.", "Melhore todas as armas até o nível máximo.", "すべての武器を最大レベルまで強化する。", "모든 무기를 최고 레벨까지 강화하세요.", "将所有武器强化到最高等级。", "將所有武器強化到最高等級。");
        put("Upgrade all pods to their highest level.", "Améliorez tous les pods au niveau maximal.", "Verbessere alle Pods auf die höchste Stufe.", "Potenzia tutti i pod al livello massimo.", "Melhore todos os pods até o nível máximo.", "すべてのポッドを最大レベルまで強化する。", "모든 포드를 최고 레벨까지 강화하세요.", "将所有辅助机强化到最高等级。", "將所有輔助機強化到最高等級。");
        put("Hack for the first time.", "Piratez pour la première fois.", "Hacke zum ersten Mal.", "Esegui il tuo primo hacking.", "Hackeie pela primeira vez.", "初めてハッキングする。", "처음으로 해킹하세요.", "首次进行骇入。", "首次進行駭入。");
        put("Destroy 100 machines by hacking.", "Détruisez 100 machines par piratage.", "Zerstöre 100 Maschinen durch Hacken.", "Distruggi 100 macchine con l'hacking.", "Destrua 100 máquinas hackeando.", "ハッキングで機械生命体を100体破壊する。", "해킹으로 기계 생명체 100기를 파괴하세요.", "通过骇入破坏100个机械生命体。", "透過駭入破壞100個機械生命體。");
        put("Destroy 50 enemies by remote control.", "Détruisez 50 ennemis par contrôle à distance.", "Zerstöre 50 Gegner per Fernsteuerung.", "Distruggi 50 nemici con il controllo remoto.", "Destrua 50 inimigos por controle remoto.", "リモートコントロールで敵を50体破壊する。", "원격 조종으로 적 50기를 파괴하세요.", "通过远程操控破坏50个敌人。", "透過遠端操控破壞50個敵人。");
        put("Destroy 50 machines as A2 in berserk mode.", "Détruisez 50 machines en mode berserk avec A2.", "Zerstöre als A2 im Berserkermodus 50 Maschinen.", "Distruggi 50 macchine con A2 in modalità berserk.", "Destrua 50 máquinas com A2 no modo berserk.", "A2のバーサーカーモードで機械生命体を50体破壊する。", "A2의 버서커 모드로 기계 생명체 50기를 파괴하세요.", "以A2的狂暴模式破坏50个机械生命体。", "以A2的狂暴模式破壞50個機械生命體。");
        put("Destroy 255 enemies in a flight unit.", "Détruisez 255 ennemis à bord d'une unité de vol.", "Zerstöre 255 Gegner in einer Flugeinheit.", "Distruggi 255 nemici con un'unità di volo.", "Destrua 255 inimigos em uma unidade de voo.", "飛行ユニットで敵を255体破壊する。", "비행 유닛으로 적 255기를 파괴하세요.", "驾驶飞行装置破坏255个敌人。", "駕駛飛行裝置破壞255個敵人。");
        put("Gather from hidden harvest points 10 times.", "Récoltez 10 fois sur des points de collecte cachés.", "Sammle 10-mal an versteckten Sammelpunkten.", "Raccogli 10 volte da punti di raccolta nascosti.", "Colete 10 vezes em pontos de coleta ocultos.", "隠された採取ポイントで10回採取する。", "숨겨진 채집 지점에서 10번 채집하세요.", "在隐藏的采集点采集10次。", "在隱藏的採集點採集10次。");
        put("Find all pods.", "Trouvez tous les pods.", "Finde alle Pods.", "Trova tutti i pod.", "Encontre todos os pods.", "すべてのポッドを見つける。", "모든 포드를 찾으세요.", "找到所有辅助机。", "找到所有輔助機。");
        put("Hold 100,000 G at once.", "Possédez 100 000 G en même temps.", "Besitze 100.000 G auf einmal.", "Possiedi 100.000 G contemporaneamente.", "Tenha 100.000 G de uma vez.", "一度に100,000 Gを所持する。", "한 번에 100,000 G를 보유하세요.", "同时持有100,000 G。", "同時持有100,000 G。");
        put("Ride animals for 5 km.", "Parcourez 5 km à dos d'animal.", "Reite 5 km auf Tieren.", "Cavalca animali per 5 km.", "Monte em animais por 5 km.", "動物に乗って5 km移動する。", "동물을 타고 5 km를 이동하세요.", "骑乘动物移动5 km。", "騎乘動物移動5 km。");
        put("Catch 20 kinds of fish.", "Pêchez 20 espèces de poissons.", "Fange 20 Fischarten.", "Pesca 20 specie di pesci.", "Pesque 20 tipos de peixes.", "魚を20種類釣る。", "물고기 20종을 낚으세요.", "钓到20种鱼。", "釣到20種魚。");
        put("Destroy 10 friendly machines.", "Détruisez 10 machines pacifiques.", "Zerstöre 10 friedliche Maschinen.", "Distruggi 10 macchine amichevoli.", "Destrua 10 máquinas amigáveis.", "友好的な機械生命体を10体破壊する。", "우호적인 기계 생명체 10기를 파괴하세요.", "破坏10个友好的机械生命体。", "破壞10個友好的機械生命體。");
        put("Discover 2B's secret 10 times.", "Découvrez 10 fois le secret de 2B.", "Entdecke 10-mal das Geheimnis von 2B.", "Scopri il segreto di 2B 10 volte.", "Descubra o segredo de 2B 10 vezes.", "2Bの秘密を10回知る。", "2B의 비밀을 10번 알아내세요.", "发现2B的秘密10次。", "發現2B的祕密10次。");
        put("Play for an hour as 9S without his shorts.", "Jouez une heure avec 9S sans son short.", "Spiele eine Stunde als 9S ohne seine Shorts.", "Gioca per un'ora con 9S senza pantaloncini.", "Jogue por uma hora com 9S sem o short.", "ズボンを脱いだ9Sで1時間プレイする。", "바지를 벗은 9S로 1시간 동안 플레이하세요.", "以没穿短裤的9S游玩1小时。", "以沒穿短褲的9S遊玩1小時。");
        put("Use Emil's shop.", "Utilisez la boutique d'Emil.", "Nutze Emils Laden.", "Usa il negozio di Emil.", "Use a loja de Emil.", "エミールショップを利用する。", "에밀의 상점을 이용하세요.", "使用艾米尔的商店。", "使用艾米爾的商店。");
        put("Defeat the Emils.", "Battez les Emil.", "Besiege die Emils.", "Sconfiggi gli Emil.", "Derrote os Emils.", "エミールたちを倒す。", "에밀들을 쓰러뜨리세요.", "击败艾米尔们。", "擊敗艾米爾們。");
        put("Reach all the endings.", "Obtenez toutes les fins.", "Erreiche alle Enden.", "Raggiungi tutti i finali.", "Alcance todos os finais.", "すべてのエンディングに到達する。", "모든 엔딩을 보세요.", "达成所有结局。", "達成所有結局。");
        put("Visit the place of memories.", "Visitez le lieu des souvenirs.", "Besuche den Ort der Erinnerungen.", "Visita il luogo dei ricordi.", "Visite o lugar das memórias.", "思い出の場所を訪れる。", "추억의 장소를 방문하세요.", "前往回忆之地。", "前往回憶之地。");
    }
}
