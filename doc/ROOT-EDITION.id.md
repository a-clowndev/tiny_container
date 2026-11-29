# Tiny Container Root Edition — panduan singkat

Fork eksperimental dari Cateners/tiny_container. Mode PRoot asli tetap tersedia; mode native chroot hanya untuk perangkat ARM64 Android 9+ yang sudah root. Aplikasi memiliki package ID sendiri, `io.github.ariopratomo.tinycontainerroot`, sehingga data terpisah dari upstream.

1. Cadangkan rootfs. Gunakan distro ARM64 tepercaya dan impor lewat pengelola kontainer biasa.
2. Hentikan PRoot sepenuhnya; jangan menjalankan dua runtime pada rootfs yang sama.
3. Pilih kontainer, tekan **Chroot native (eksperimental)** lalu **Periksa**.
4. Baca peringatan, izinkan root hanya jika percaya APK ini. SELinux harus tetap **enforcing**.
5. Jika pemeriksaan sukses, tekan **Mulai shell**. Coba `id` dan `cat /proc/self/status`. Program Linux berjalan sebagai UID aplikasi Android, **bukan root Android**.
6. Bila rootfs sudah memiliki TigerVNC dan desktop, siapkan kata sandi VNC, jalankan server hanya pada loopback port 5906, lalu tekan **Buka VNC**. Desktop native belum otomatis dimulai.
7. Tekan **Hentikan** atau ketik `exit`; pastikan proses berakhir.

Tidak semua ROM, kernel, root manager atau rootfs kompatibel. Jangan menonaktifkan SELinux. Mode native ini bukan sandbox keamanan; tidak mendukung apt sebagai root, systemd/Docker, atau integrasi audio/GPU bawaan pada tahap alpha. Jangan gunakan rootfs yang tidak tepercaya.

Build dan pengujian: [Root Edition guide](ROOT-EDITION.md). Status APK debug: [Actions](https://github.com/ariopratomo/tiny_container/actions). Sebelum menguji di HP utama, baca [checklist perangkat](ROOT-EDITION.md#device-validation-gate). Belum ada klaim kelulusan pengujian fisik.
