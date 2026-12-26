package io.github.nierrecomp;

import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.os.BatteryManager;
import android.os.Handler;
import android.os.HandlerThread;
import android.util.Log;

/** Reads the battery's current and voltage once a second while the game is in front, on a thread of its own. */
final class PowerSampler implements Runnable {
    private final Context context;
    private final BatteryManager battery;
    private final HandlerThread thread = new HandlerThread("nier-power", android.os.Process.THREAD_PRIORITY_BACKGROUND);
    private final Handler handler;
    private final DeviceMode mode;

    PowerSampler(Context c) {
        context = c.getApplicationContext();
        battery = (BatteryManager) context.getSystemService(Context.BATTERY_SERVICE);
        thread.start();
        handler = new Handler(thread.getLooper());
        mode = new DeviceMode(context, handler);
        handler.postDelayed(new Runnable() {  // the log's start is the runtime's
            @Override
            public void run() { mode.start(); }
        }, 1000);
        if (battery != null) handler.postDelayed(this, 1000);
    }

    void stop() {
        handler.removeCallbacksAndMessages(null);
        handler.post(new Runnable() {
            @Override
            public void run() { mode.stop(); }
        });
        thread.quitSafely();
    }

    @Override
    public void run() {
        try {
            Intent now = context.registerReceiver(null, new IntentFilter(Intent.ACTION_BATTERY_CHANGED));
            if (now != null)
                Live.power(battery.getLongProperty(BatteryManager.BATTERY_PROPERTY_CURRENT_NOW),
                        now.getIntExtra(BatteryManager.EXTRA_VOLTAGE, 0),
                        now.getIntExtra(BatteryManager.EXTRA_LEVEL, -1),
                        now.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, 0),
                        now.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0) != 0);
        } catch (RuntimeException e) {  // no battery service here: the log goes without
            Log.w(GameActivity.TAG, "power: not available", e);
            return;
        }
        handler.postDelayed(this, 1000);
    }
}
