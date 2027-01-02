package io.github.nierrecomp;

import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;

/**
 * Says in the log what the UI thread is doing when it has not answered for 3 seconds. Android ends an app whose UI thread does not take
 * its input for 5, without a crash or a trace that could be exported: seen once as the app starting anew after the lock screen.
 */
final class StuckWatch extends Thread {
    private static final long EVERY = 1000, LONG = 3000;  // ms
    private final Handler ui = new Handler(Looper.getMainLooper());
    private volatile boolean ending;
    private volatile long answered;

    StuckWatch() {
        super("stuck watch");
        setDaemon(true);
    }

    void end() {
        ending = true;
        interrupt();
    }

    @Override
    public void run() {
        Runnable answer = new Runnable() {
            @Override
            public void run() { answered = SystemClock.uptimeMillis(); }
        };
        while (!ending) {
            long asked = SystemClock.uptimeMillis();  // stands still while the device sleeps
            answered = 0;
            ui.post(answer);
            boolean told = false;
            try {
                do {
                    Thread.sleep(told || answered == 0 && SystemClock.uptimeMillis() - asked > EVERY ? 100 : EVERY);
                    if (answered != 0 || told || SystemClock.uptimeMillis() - asked < LONG) continue;
                    told = true;
                    StringBuilder s = new StringBuilder("android: the UI thread has not answered for 3 s. It is at:");
                    for (StackTraceElement e : Looper.getMainLooper().getThread().getStackTrace()) s.append("\n    ").append(e);
                    Live.log(s.toString());
                } while (answered == 0 && !ending);
            } catch (InterruptedException e) {
                return;
            }
            if (told) Live.log("android: the UI thread answers again after " + (answered - asked) + " ms");
        }
    }
}
