package org.munch.sleepfix;
import android.os.Build;
import android.util.Log;
import io.github.libxposed.api.XposedInterface;
import io.github.libxposed.api.XposedModule;
import java.io.File;
public final class SleepFix extends XposedModule {
 private static final String TARGET="com.android.server.biometrics.sensors.fingerprint.util.ProximitySensorManager";
 private volatile boolean installed;
 private volatile XposedInterface.HookHandle loaderHook;
 @Override public void onModuleLoaded(ModuleLoadedParam param) {
  log(Log.INFO,"MunchSleepFix","Loaded in "+param.getProcessName()+"; systemServer="+param.isSystemServer());
 }
 private synchronized void install(Class<?> target) throws Exception {
  if(installed) return;
  hook(target.getDeclaredMethod("register")).setExceptionMode(XposedInterface.ExceptionMode.PROTECTIVE).intercept(chain -> {
   log(Log.INFO,"MunchSleepFix","Skipped fingerprint-only proximity registration");
   return null;
  });
  installed=true;
  if(loaderHook!=null) loaderHook.unhook();
  log(Log.INFO,"MunchSleepFix","Installed fingerprint proximity guard");
 }
 @Override public void onSystemServerStarting(SystemServerStartingParam param) {
  log(Log.INFO,"MunchSleepFix","Starting: sdk="+Build.VERSION.SDK_INT+" marker="+new File("/proc/oplus_frame_boost/munch_timing").exists());
  if(Build.VERSION.SDK_INT!=37 || !new File("/proc/oplus_frame_boost/munch_timing").exists()) return;
  try {
   try { install(param.getClassLoader().loadClass(TARGET)); return; }
   catch(ClassNotFoundException expected) { log(Log.INFO,"MunchSleepFix","Waiting for Oplus service class loader"); }
   loaderHook=hook(ClassLoader.class.getDeclaredMethod("loadClass",String.class,boolean.class)).setExceptionMode(XposedInterface.ExceptionMode.PROTECTIVE).intercept(chain -> {
    Object result=chain.proceed();
    if(!installed && TARGET.equals(chain.getArg(0)) && result instanceof Class<?>) install((Class<?>)result);
    return result;
   });
  } catch(Throwable e) { log(Log.ERROR,"MunchSleepFix","Could not install guard",e); }
 }
}
