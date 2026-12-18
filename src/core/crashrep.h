/* Crash reports, sent by themselves once the viewer agrees (asked once, after the first crash; Settings > About too).
   Only a real crash (the app's own crash record) is sent, never a normal session, never a session the TV ended (that
   one only counts). At the next start the crashed session's last lines and its record are copied aside before this
   session writes, then scrubbed and sealed to the developer's key exactly as Share logs does (only the private key
   opens them) and posted to the project's relay (a free Cloudflare Worker, tools/crashrelay), which keeps them 30
   days. A crash in the first 30 s of a session is sent before the window opens (a start that keeps failing still
   reports); any other once the app has run a few seconds, on a thread of its own. Three tries, or 7 days, then it is
   dropped. A build without the relay's address (SB_CRASH_URL) does none of this. */
#ifndef SB_CRASHREP_H
#define SB_CRASHREP_H
#include <stddef.h>

void crashrep_snapshot(const char *dataDir, const char *logPath); /* applog_start, before this session writes a line */
void crashrep_start(void);        /* main, once the settings are read: drops a refused report, sends an early one */
void crashrep_tick(void);         /* every frame: sends a waiting report once the app has run a few seconds */
int  crashrep_asking(void);       /* a report waits for the viewer's answer (the card asks) */
void crashrep_answer(int choice); /* 1 send, now and from now on; 0 not this one; -1 never (no more asking) */
int  crashrep_available(void);
const char *crashrep_logs_url(void); /* Share logs on the same relay (<relay>/l); "" when this build has none */
const char *crashrep_platform(void);
const char *crashrep_arch(void);    /* arm64, armv7, x86_64, x86 or "" */
const char *crashrep_form(void);    /* tv, phone, desktop */
void crashrep_stage(const char *name); /* where a start is (window, gpu, network, fonts, account, frame); NULL once it is up. A start that never comes up is reported at the next */
const char *crashrep_net(void);     /* the network as the TV last told it ("wifi, online"), "?" where the platform does not say */ /* "webos", ... as the relay knows it */    /* this build can send reports (the Settings row shows) */
int  crashrep_power_on(void);    /* the TV's screen is on (webOS says Active; 1 where nothing says otherwise) */
void crashrep_power(const char *state); /* the platform's own power signal: "Active" is on, anything else off ("[life] power: X" on a change) */
/* the context the reports carry, one line per topic, written to the log when it changes ("[ctx] <topic> <words>"):
   tv (what the TV can do and what the app learned of it), audio (where the sound goes, passthrough), storage (USB drive,
   the torrent window), conv (a DTS / Dolby Vision conversion and how it kept up), film (a film's whole run: stalls,
   link, relay, subtitles). Share logs list the latest of each; a crash report carries the latest of each before it */
void crashrep_ctx(const char *topic, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void crashrep_ctx_soft(const char *topic, const char *fmt, ...) __attribute__((format(printf, 2, 3))); /* the same, only while the topic has no line yet */
int  crashrep_ctx_dump(char *out, size_t cap);
void crashrep_film_weight(int w); /* before crashrep_film_end: how much trouble the film had (a failure, stalls): the day's one summary is the worst film's while it hasn't gone */
void crashrep_perf_second(int fps, double targetFps, int film, const char *screen); /* main loop, once a second: the frame rate for the perf line; a sustained low rate in the menus sends a summary */
void crashrep_perf_mem(int rssMb, int tvFreeMb, int tvTotalMb); /* the memory guard's look: the high and low water */
void crashrep_perf_note(const char *note); /* the last film's own numbers (styled subtitles, seek previews) for the perf line */
void crashrep_film_end(void); /* a film ended (or its conversion failed): kept as the day's one summary, sent later while nothing plays (Help improve playback) */ /* the latest line of each topic, one a line: its length */
void crashrep_set_net(const char *now); /* the platform's own network watch: "ethernet|wifi|none, online|no internet" ("[ctx] net" on a change) */
#endif
