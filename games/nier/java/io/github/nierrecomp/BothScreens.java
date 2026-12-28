package io.github.nierrecomp;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.hardware.display.DisplayManager;
import android.hardware.display.VirtualDisplay;
import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioPlaybackCaptureConfiguration;
import android.media.AudioRecord;
import android.media.AudioTimestamp;
import android.media.MediaCodec;
import android.media.MediaCodecInfo;
import android.media.MediaFormat;
import android.media.MediaMuxer;
import android.media.projection.MediaProjection;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.IBinder;
import android.os.Looper;
import android.util.DisplayMetrics;
import android.util.Log;
import android.view.PixelCopy;
import android.view.Surface;
import android.view.Window;

import java.io.File;
import java.io.IOException;
import java.nio.ByteBuffer;

/**
 * Records both screens and the game's sound into one MP4 with two pictures, for the showcase video (GameMenu's button).
 * The main screen comes from Android's own screen capture, which only reaches that one; the second screen's window is copied
 * (PixelCopy). Every frame has the time of the same clock, so both pictures fit each other.
 */
final class BothScreens {
    private static final int LONGEST = 180;  // seconds; then it stops by itself
    private static final int TOP_RATE = 12_000_000, LOW_RATE = 3_000_000, SOUND_RATE = 160_000, HERTZ = 48000;

    interface Done { void run(File file, String problem); }

    private final Handler main = new Handler(Looper.getMainLooper());
    private final MediaProjection projection;
    private final Window second;
    private final File file;
    private final Done done;
    private final HandlerThread copier = new HandlerThread("second screen copy");
    private Handler copies;
    private MediaMuxer muxer;
    private MediaCodec top, low, sound;
    private Surface topIn, lowIn;
    private VirtualDisplay mirror;
    private AudioRecord heard;
    private Thread[] writers;
    private int tracks, known;     // under muxer's lock
    private boolean muxing;        // under muxer's lock
    private long zero;             // microseconds of System.nanoTime
    private volatile boolean on;
    private boolean ended;
    private volatile String problem;
    private volatile long loudest;
    private volatile int copied, failed;

    BothScreens(MediaProjection projection, Window second, File file, Done done) {
        this.projection = projection;
        this.second = second;
        this.file = file;
        this.done = done;
    }

    /** On the main thread. sound: RECORD_AUDIO was granted. */
    void start(Context c, boolean withSound) throws IOException {
        try {
            begin(c, withSound);
        } catch (IOException | RuntimeException e) {
            ended = true;
            on = false;
            release();
            file.delete();
            throw e;
        }
    }

    private void begin(Context c, boolean withSound) throws IOException {
        DisplayMetrics m = new DisplayMetrics();
        c.getSystemService(DisplayManager.class).getDisplay(android.view.Display.DEFAULT_DISPLAY).getRealMetrics(m);
        int w = m.widthPixels & ~1, h = m.heightPixels & ~1;
        final int lw = second.getDecorView().getWidth() & ~1, lh = second.getDecorView().getHeight() & ~1;
        if (lw <= 0 || lh <= 0) throw new IOException("the second screen is not there yet");
        muxer = new MediaMuxer(file.getPath(), MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4);
        top = video(w, h, TOP_RATE);
        topIn = top.createInputSurface();
        low = video(lw, lh, LOW_RATE);
        lowIn = low.createInputSurface();
        if (withSound) openSound();
        tracks = sound == null ? 2 : 3;
        zero = System.nanoTime() / 1000;
        on = true;
        top.start();
        low.start();
        projection.registerCallback(new MediaProjection.Callback() {  // Android 14 and later insist on one
            @Override
            public void onStop() { stop(); }
        }, main);
        mirror = projection.createVirtualDisplay("both screens", w, h, m.densityDpi,
                DisplayManager.VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR, topIn, null, null);
        copier.start();
        copies = new Handler(copier.getLooper());
        final Bitmap picture = Bitmap.createBitmap(lw, lh, Bitmap.Config.ARGB_8888);
        copies.post(new Runnable() {
            @Override
            public void run() { copy(picture); }
        });
        if (sound != null) {
            sound.start();
            heard.startRecording();
        }
        writers = new Thread[tracks + (sound == null ? 0 : 1)];
        writers[0] = writer("top picture", top);
        writers[1] = writer("low picture", low);
        if (sound != null) {
            writers[2] = writer("sound", sound);
            writers[3] = new Thread("game sound") {
                @Override
                public void run() { listen(); }
            };
        }
        for (Thread t : writers) t.start();
        main.postDelayed(limit, LONGEST * 1000L);
        Live.log("both screens: recording " + w + "x" + h + " and " + lw + "x" + lh + (sound == null ? ", no sound" : ", with sound"));
    }

    private final Runnable limit = new Runnable() {
        @Override
        public void run() { BothScreens.this.stop(); }
    };

    /** On the main thread; done is told there too, once the file is closed. */
    void stop() {
        if (ended) return;
        ended = true;
        on = false;
        main.removeCallbacks(limit);
        new Thread("recording end") {
            @Override
            public void run() {
                finish();
                main.post(new Runnable() {
                    @Override
                    public void run() { done.run(file, problem); }
                });
            }
        }.start();
    }

    private void finish() {
        try {
            copier.quitSafely();
            copier.join(1000);  // nothing draws into the encoder any more
            top.signalEndOfInputStream();
            low.signalEndOfInputStream();
            for (Thread t : writers) t.join(4000);
            for (Thread t : writers) if (t.isAlive()) fail(t.getName() + " did not end", null);
            synchronized (muxer) {
                if (muxing) muxer.stop();
                else fail("nothing was recorded", null);
                muxing = false;
            }
        } catch (InterruptedException | RuntimeException e) {
            fail("the end", e);
        }
        Live.log("both screens: " + copied + " copies of the second screen, " + failed + " failed, loudest sample " + loudest
                + ", " + file.length() / 1000 + " kB" + (problem == null ? "" : ", " + problem));
        release();
    }

    private void release() {
        try {
            if (mirror != null) mirror.release();
            projection.stop();
            for (MediaCodec c : new MediaCodec[] {top, low, sound}) if (c != null) c.release();
            if (topIn != null) topIn.release();
            if (lowIn != null) lowIn.release();
            if (heard != null) heard.release();
            if (muxer != null) muxer.release();
            copier.quit();
        } catch (RuntimeException e) {
            Log.w(GameActivity.TAG, "both screens: release", e);
        }
    }

    private void fail(String what, Exception e) {
        Log.w(GameActivity.TAG, "both screens: " + what, e);
        if (problem == null) problem = what + (e == null ? "" : ": " + e);
    }

    private static MediaCodec video(int w, int h, int rate) throws IOException {
        IOException last = null;
        for (String type : new String[] {MediaFormat.MIMETYPE_VIDEO_HEVC, MediaFormat.MIMETYPE_VIDEO_AVC}) {
            MediaCodec c = null;
            try {
                c = MediaCodec.createEncoderByType(type);
                MediaFormat f = MediaFormat.createVideoFormat(type, w, h);
                f.setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface);
                f.setInteger(MediaFormat.KEY_BIT_RATE, type.equals(MediaFormat.MIMETYPE_VIDEO_AVC) ? rate * 3 / 2 : rate);
                f.setInteger(MediaFormat.KEY_FRAME_RATE, 60);
                f.setFloat(MediaFormat.KEY_MAX_FPS_TO_ENCODER, 60);
                f.setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 1);
                f.setLong(MediaFormat.KEY_REPEAT_PREVIOUS_FRAME_AFTER, 100_000);
                c.configure(f, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE);
                return c;
            } catch (IOException | RuntimeException e) {
                if (c != null) c.release();
                last = new IOException(type + " " + w + "x" + h, e);
            }
        }
        throw last;
    }

    // Without sound rather than not at all.
    private void openSound() {
        try {
            AudioFormat f = new AudioFormat.Builder().setEncoding(AudioFormat.ENCODING_PCM_16BIT).setSampleRate(HERTZ)
                    .setChannelMask(AudioFormat.CHANNEL_IN_STEREO).build();
            heard = new AudioRecord.Builder().setAudioFormat(f).setBufferSizeInBytes(HERTZ)
                    .setAudioPlaybackCaptureConfig(new AudioPlaybackCaptureConfiguration.Builder(projection)
                            .addMatchingUid(android.os.Process.myUid()).build()).build();
            MediaFormat a = MediaFormat.createAudioFormat(MediaFormat.MIMETYPE_AUDIO_AAC, HERTZ, 2);
            a.setInteger(MediaFormat.KEY_AAC_PROFILE, MediaCodecInfo.CodecProfileLevel.AACObjectLC);
            a.setInteger(MediaFormat.KEY_BIT_RATE, SOUND_RATE);
            sound = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_AUDIO_AAC);
            sound.configure(a, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE);
        } catch (IOException | RuntimeException e) {
            Log.w(GameActivity.TAG, "both screens: no sound", e);
            Live.log("both screens: no sound: " + e);
            if (heard != null) heard.release();
            if (sound != null) sound.release();
            heard = null;
            sound = null;
        }
    }

    // One copy after the other, at most 60 a second.
    private void copy(final Bitmap picture) {
        if (!on) return;
        final long began = System.nanoTime();
        PixelCopy.OnPixelCopyFinishedListener next = new PixelCopy.OnPixelCopyFinishedListener() {
            @Override
            public void onPixelCopyFinished(int result) {
                if (!on) return;
                if (result == PixelCopy.SUCCESS) copied++;
                else failed++;
                if (result == PixelCopy.SUCCESS || copied == 0) draw(picture);  // the encoder has to get one to begin
                long left = 16 - (System.nanoTime() - began) / 1_000_000;
                copies.postDelayed(new Runnable() {
                    @Override
                    public void run() { copy(picture); }
                }, Math.max(0, left));
            }
        };
        try {
            PixelCopy.request(second, new Rect(0, 0, picture.getWidth(), picture.getHeight()), picture, next, copies);
        } catch (IllegalArgumentException e) {  // its window has no picture now
            next.onPixelCopyFinished(PixelCopy.ERROR_SOURCE_NO_DATA);
        }
    }

    private void draw(Bitmap picture) {
        try {
            Canvas c = lowIn.lockHardwareCanvas();
            c.drawColor(Color.BLACK);
            c.drawBitmap(picture, 0, 0, (Paint) null);
            lowIn.unlockCanvasAndPost(c);
        } catch (RuntimeException e) {
            fail("second screen", e);
        }
    }

    private void listen() {
        byte[] some = new byte[1024 * 4];
        long frames = 0, first = -1;
        AudioTimestamp at = new AudioTimestamp();
        try {
            while (true) {
                boolean last = !on;
                int n = last ? 0 : heard.read(some, 0, some.length);
                if (n < 0) {
                    fail("sound: read " + n, null);
                    last = true;
                    n = 0;
                }
                if (first < 0 && n > 0) {
                    // Of the first sample: the clock says when a later one was heard.
                    first = heard.getTimestamp(at, AudioTimestamp.TIMEBASE_MONOTONIC) == AudioRecord.SUCCESS && at.nanoTime > 0
                            ? at.nanoTime / 1000 - at.framePosition * 1_000_000 / HERTZ
                            : System.nanoTime() / 1000 - (n / 4) * 1_000_000L / HERTZ;
                }
                for (int k = 0; k + 1 < n; k += 2) {
                    int v = Math.abs((some[k] & 255) | some[k + 1] << 8);
                    if (v > loudest) loudest = v;
                }
                int i;
                do i = sound.dequeueInputBuffer(100_000); while (i < 0 && (on || last));
                if (i < 0) continue;
                ByteBuffer b = sound.getInputBuffer(i);
                b.clear();
                b.put(some, 0, n);
                long time = (first < 0 ? System.nanoTime() / 1000 : first) + frames * 1_000_000 / HERTZ;
                sound.queueInputBuffer(i, 0, n, time, last ? MediaCodec.BUFFER_FLAG_END_OF_STREAM : 0);
                frames += n / 4;
                if (last) return;
            }
        } catch (IllegalStateException e) {
            fail("sound", e);
        }
    }

    private Thread writer(final String name, final MediaCodec codec) {
        return new Thread(name) {
            @Override
            public void run() {
                try {
                    write(codec);
                } catch (InterruptedException | RuntimeException e) {
                    fail(name, e);
                }
            }
        };
    }

    private void write(MediaCodec codec) throws InterruptedException {
        MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
        int track = -1;
        long before = -1;
        while (true) {
            int i = codec.dequeueOutputBuffer(info, 100_000);
            if (i == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                synchronized (muxer) {
                    track = muxer.addTrack(codec.getOutputFormat());
                    if (++known == tracks) {
                        muxer.start();
                        muxing = true;
                        muxer.notifyAll();
                    }
                    long until = System.currentTimeMillis() + 3000;
                    while (!muxing && System.currentTimeMillis() < until) muxer.wait(200);
                    if (!muxing) throw new IllegalStateException("another picture or the sound never began");
                }
                continue;
            }
            if (i < 0) continue;
            long time = info.presentationTimeUs - zero;
            boolean config = (info.flags & MediaCodec.BUFFER_FLAG_CODEC_CONFIG) != 0;
            if (info.size > 0 && !config && time >= 0 && time > before) {
                before = time;
                info.presentationTimeUs = time;
                ByteBuffer b = codec.getOutputBuffer(i);
                synchronized (muxer) {
                    if (muxing) muxer.writeSampleData(track, b, info);
                }
            }
            boolean last = (info.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0;
            codec.releaseOutputBuffer(i, false);
            if (last) return;
        }
    }

    /** Android only lets an app capture the screen while a service of this kind runs. */
    public static final class Permit extends Service {
        static Runnable ready;  // once, on the main thread

        @Override
        public IBinder onBind(Intent i) { return null; }

        @Override
        public int onStartCommand(Intent i, int flags, int id) {
            getSystemService(NotificationManager.class).createNotificationChannel(
                    new NotificationChannel("recording", Lang.t("Grabación", "Recording"), NotificationManager.IMPORTANCE_LOW));
            startForeground(1, new Notification.Builder(this, "recording").setSmallIcon(android.R.drawable.presence_video_online)
                    .setContentTitle(Lang.t("Grabando las dos pantallas", "Recording both screens")).build(),
                    ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION);
            Runnable r = ready;
            ready = null;
            if (r != null) r.run();
            else stopSelf();
            return START_NOT_STICKY;
        }
    }
}
