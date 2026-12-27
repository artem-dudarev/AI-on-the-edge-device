# Parameter `KeepLogsInMemory`
Default Value: `false`

Keep the log and the data files in PSRAM instead of writing them to the SD-Card.

The log keeps the last 128 kB of messages, and the files in `/log/data` share a 192 kB RAM disk, where the oldest file is deleted when free space runs low. Both are lost on every reboot.

The setting takes effect after a reboot.
