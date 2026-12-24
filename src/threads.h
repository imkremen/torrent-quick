#pragma once

/**
 * Makes libtorrent wait for its threads on Windows.
 *
 * The libtorrent 2.1.3 of MSYS2 starts the timer thread of Boost.Asio as a thread of Windows in one of its parts, and waits
 * for it with pthread_join() in another. That fails at once, as it gets the wrong kind of handle, and the memory is freed
 * while the thread still reads it: the program crashes now and then when a session ends or a torrent is made.
 * The library stays as it is; only its call of pthread_join() goes through a function here that knows both kinds.
 * With a library that does not mix them this does nothing.
 */
void waitForThreadsOfLibtorrent();
