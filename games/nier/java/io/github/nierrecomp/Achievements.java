package io.github.nierrecomp;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;

/**
 * The game's achievements, which its Switch version neither shows nor keeps: their names, and which are earned, in a small file
 * of the port's own (achievements.txt: a number and when it was earned, 0 when that was before the port kept it). One list for
 * all saves. SPOILERS: this file names what happens in the story. The menu keeps those with `hidden` closed until earned.
 */
final class Achievements {
    static final int COUNT = 47;
    private static final String FILE = "achievements.txt";

    static final class One {
        final int number;     // as in the game's code
        final String name, es, en;
        final boolean hidden;  // it or its name tells the story
        final int counter, goal;  // of Live.achievements(), -1: not counted

        One(int number, boolean hidden, String name, String es, String en, int counter, int goal) {
            this.number = number;
            this.hidden = hidden;
            this.name = name;
            this.es = es;
            this.en = en;
            this.counter = counter;
            this.goal = goal;
        }

        String text() { return Lang.t(es, en); }
    }

    private static final One[] ALL = new One[COUNT];

    private static void put(int n, boolean hidden, String name, String es, String en) { put(n, hidden, name, es, en, -1, 0); }

    private static void put(int n, boolean hidden, String name, String es, String en, int counter, int goal) {
        ALL[n] = new One(n, hidden, name, es, en, counter, goal);
    }

    static {
        put(0, true, "Resuscitated Body", "Despierta en el Búnker.", "Wake up in the Bunker.");
        put(1, true, "Vestiges of Prosperity", "Llega a las ruinas de la ciudad.", "Reach the city ruins.");
        put(2, true, "It's a Healthy Baby Boy!", "Termina la zona del desierto.", "Finish the desert.");
        put(3, true, "We Await Your Next Visit", "Termina el parque de atracciones.", "Finish the amusement park.");
        put(4, true, "Creation and Insurrection", "Termina la nave alienígena.", "Finish the alien ship.");
        put(5, true, "The Mechanical Kingdom", "Termina el castillo del bosque.", "Finish the forest castle.");
        put(6, true, "Ruler of the Deep", "Termina la ciudad inundada.", "Finish the flooded city.");
        put(7, true, "Those Who Love Humans", "Termina la ciudad copiada.", "Finish the copied city.");
        put(8, true, "Iron Soul", "Termina la fábrica abandonada.", "Finish the abandoned factory.");
        put(9, true, "One Battle Ends", "Consigue el final A.", "Reach ending A.");
        put(10, true, "A New Battle Begins", "Consigue el final B.", "Reach ending B.");
        put(11, true, "Final Wish", "Sigue la historia después del final B.", "Follow the story after ending B.");
        put(12, true, "Treacherous Blade", "Juega por primera vez con A2.", "Play as A2 for the first time.");
        put(13, true, "Farewell, Pascal", "Cumple la última petición de Pascal.", "Grant Pascal's last request.");
        put(14, true, "Justice", "Detén todas las unidades de recursos.", "Stop all the resource units.");
        put(15, true, "Crime and Punishment", "Acompaña a Devola y Popola hasta el final.", "Be with Devola and Popola at the end.");
        put(16, true, "Leaving for the New World", "Consigue el final de 9S.", "Reach 9S's ending.");
        put(17, true, "Beautiful World", "Consigue el final de A2.", "Reach A2's ending.");
        put(18, true, "The Minds That Emerged", "Mira los créditos finales.", "See the final credits.");
        put(19, false, "The Circle of Death", "Haz que recojan tu cuerpo.", "Have your body collected.");
        put(20, false, "Cherish Our Resources", "Haz que se recojan 100 cuerpos.", "Have 100 bodies collected.", 0, 100);
        put(21, false, "First Errand", "Completa una misión secundaria.", "Complete a side quest.");
        put(22, false, "The Mercenary", "Completa el 80 % de las misiones secundarias.", "Complete 80% of the side quests.");
        put(23, false, "Information Master", "Encuentra el 80 % de los archivos.", "Find 80% of the archives.");
        put(24, false, "Destruction Is My Job", "Desbloquea el 80 % de los datos de unidades.", "Unlock 80% of the unit data.");
        put(25, false, "Chip Collector", "Reúne el 80 % de los chips.", "Collect 80% of the plug-in chips.");
        put(26, false, "Weapons Maniac", "Consigue todos los programas de pod.", "Get all the pod programs.");
        put(27, false, "Tools of the Trade", "Mejora un arma al máximo.", "Upgrade a weapon to its highest level.");
        put(28, false, "Inorganic Blade", "Mejora todas las armas al máximo.", "Upgrade all weapons to their highest level.");
        put(29, false, "Supreme Support Weapons", "Mejora todos los pods al máximo.", "Upgrade all pods to their highest level.");
        put(30, false, "Fighting's Not My Thing", "Piratea por primera vez.", "Hack for the first time.");
        put(31, false, "A Scanner's Power", "Destruye 100 máquinas pirateando.", "Destroy 100 machines by hacking.", 1, 100);
        put(32, false, "Machines vs. Machines", "Destruye 50 enemigos con control remoto.", "Destroy 50 enemies by remote control.", 2, 50);
        put(33, true, "The Power of Hate", "Destruye 50 máquinas en modo berserker con A2.", "Destroy 50 machines as A2 in berserk mode.", 3, 50);
        put(34, false, "Ruler of the Skies", "Destruye 255 enemigos en una unidad de vuelo.", "Destroy 255 enemies in a flight unit.", 7, 255);
        put(35, false, "Harvest King", "Recoge materiales de puntos ocultos 10 veces.", "Gather from hidden harvest points 10 times.", 4, 10);
        put(36, false, "Pod Hunter", "Encuentra todos los pods.", "Find all pods.");
        put(37, false, "Desire Without Emotion", "Ten 100.000 G a la vez.", "Hold 100,000 G at once.");
        put(38, false, "Animal Rider", "Monta en animales durante 5 km.", "Ride animals for 5 km.");
        put(39, false, "A Round by the Pond", "Pesca 20 tipos de peces.", "Catch 20 kinds of fish.", 8, 20);
        put(40, false, "Wait! Don't Kill Me!", "Destruye 10 máquinas amistosas.", "Destroy 10 friendly machines.", 5, 10);
        put(41, false, "What Are You Doing?", "Descubre el secreto de 2B 10 veces.", "Discover 2B's secret 10 times.", 6, 10);
        put(42, true, "Not That I Mind...", "Juega una hora como 9S sin pantalones.", "Play for an hour as 9S without his shorts.");
        put(43, true, "Come Take a Look!", "Usa la tienda de Emil.", "Use Emil's shop.");
        put(44, true, "Naughty Children", "Derrota a los Emil.", "Defeat the Emils.");
        put(45, true, "Transcendent Being", "Consigue todos los finales.", "Reach all the endings.");
        put(46, true, "Lunar Tear", "Visita el lugar de los recuerdos.", "Visit the place of memories.");
    }

    static One get(int number) { return ALL[number]; }

    private final File file;
    private final Map<Integer, Long> earned = new TreeMap<>();  // number, when (ms), 0: before the port kept it
    private boolean broken;  // there is a file that could not be read: it is left as it is

    Achievements(File folder) {
        file = new File(folder, FILE);
        if (!file.exists()) return;
        try (BufferedReader r = new BufferedReader(new InputStreamReader(new FileInputStream(file), "UTF-8"))) {
            for (String line; (line = r.readLine()) != null; ) {
                String[] f = line.trim().split(" ");
                try {
                    int n = Integer.parseInt(f[0]);
                    if (n >= 0 && n < COUNT && f.length > 1) earned.put(n, Long.parseLong(f[1]));
                } catch (NumberFormatException e) {
                    // not a line of ours
                }
            }
        } catch (IOException e) {
            broken = true;
        }
    }

    int count() { return earned.size(); }

    boolean has(int number) { return earned.containsKey(number); }

    /** 0: before the port kept it. */
    long when(int number) { return earned.get(number); }

    /**
     * What the game has done since, a bit for each number: `seen`, unlocked just now, and `said`, those that it answers are unlocked.
     * @return the new ones of `seen`; those only of `said` were earned earlier and are counted in earlier[0]
     */
    List<One> add(long seen, long said, long now, int[] earlier) {
        List<One> fresh = new ArrayList<>();
        earlier[0] = 0;
        for (int n = 0; n < COUNT; n++) {
            boolean here = (seen >> n & 1) != 0;
            if (has(n) || !here && (said >> n & 1) == 0) continue;
            earned.put(n, here ? now : 0);
            if (here) fresh.add(ALL[n]);
            else earlier[0]++;
        }
        if (!fresh.isEmpty() || earlier[0] > 0) keep();
        return fresh;
    }

    /** The earned ones, the last first. */
    List<One> done() {
        List<One> of = new ArrayList<>();
        for (int n : earned.keySet()) of.add(ALL[n]);
        Collections.sort(of, new Comparator<One>() {
            @Override
            public int compare(One a, One b) { return Long.compare(when(b.number), when(a.number)); }
        });
        return of;
    }

    /** Those that are not, `hidden` or not. */
    List<One> open(boolean hidden) {
        List<One> of = new ArrayList<>();
        for (One a : ALL) if (a.hidden == hidden && !has(a.number)) of.add(a);
        return of;
    }

    // Into a second file first: the list is never half written.
    private void keep() {
        if (broken) return;
        File next = new File(file.getPath() + ".new");
        try (OutputStreamWriter w = new OutputStreamWriter(new FileOutputStream(next), "UTF-8")) {
            for (Map.Entry<Integer, Long> e : earned.entrySet()) w.write(e.getKey() + " " + e.getValue() + "\n");
        } catch (IOException e) {
            Live.log("achievements: not saved: " + e);
            return;
        }
        if (!next.renameTo(file)) Live.log("achievements: not saved");
    }
}
