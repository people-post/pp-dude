package dev.pp_browser.app;

import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.os.PowerManager;

/**
 * Battery Saver watcher for native PowerMonitor (traffic-classes TC013: Background work waits while it is on). Reports
 * the state at start and on every ACTION_POWER_SAVE_MODE_CHANGED; native keeps the last one and reacts to changes.
 */
final class PpPowerMonitor extends BroadcastReceiver {
    static native void nativeOnLowPower(boolean lowPower);

    private final Context mContext;
    private final PowerManager mPower;
    private boolean mRegistered;

    PpPowerMonitor(Context context) {
        mContext = context.getApplicationContext();
        mPower = context.getSystemService(PowerManager.class);
    }

    synchronized void start() {
        if (mRegistered || mPower == null) {
            return;
        }
        mContext.registerReceiver(this, new IntentFilter(PowerManager.ACTION_POWER_SAVE_MODE_CHANGED));
        mRegistered = true;
        report();
    }

    synchronized void stop() {
        if (!mRegistered) {
            return;
        }
        mRegistered = false;
        try {
            mContext.unregisterReceiver(this);
        } catch (IllegalArgumentException ignored) {
            // Already unregistered.
        }
    }

    @Override
    public void onReceive(Context context, Intent intent) {
        report();
    }

    private void report() {
        nativeOnLowPower(mPower != null && mPower.isPowerSaveMode());
    }
}
