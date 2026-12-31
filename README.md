# EE 450 - Computer Networks | Parking Reservation System

A C++11 client connects to a main server over TCP. The main server routes requests over UDP to three services for authentication, reservations and pricing. Guests can search for parking. Members can also reserve time slots, look up bookings and cancel reservations.

| Process | Role | Loopback port |
| --- | --- | --- |
| serverM | Client connections and request routing | TCP 25100 and UDP 24100 |
| serverA | Member and guest authentication | UDP 21100 |
| serverR | Parking availability and reservations | UDP 22100 |
| serverP | Pricing and refunds | UDP 23100 |

## Local demo

On Linux with GNU Make and a C++11 compiler, run `make` in the repository root. Prepare synthetic files in the same working directory as the servers. Original course data and credentials are excluded.

- `members.txt` contains whitespace-separated ID, username and transformed password fields. See `serverA.cpp` for the transformation. For a guest-only demo, use an empty file.
- `spaces.txt` contains a space identifier followed by twelve integer time-slot values per line. See `serverR.cpp` for the availability rules.
- Set `PARKING_GUEST_PASSWORD` in the shell that runs `./serverA`. Guest access is disabled if the variable is empty or unset. Use a disposable demo value because the client takes the password as a command-line argument.

Run each server in a separate terminal, starting A, R and P before M. Then start the client from another terminal.

```sh
./client guest "$PARKING_GUEST_PASSWORD"
```

Set the same demo variable in the client shell. Use `search` followed by a lot identifier, then `quit`. Run `make clean` to remove the executables.

The portfolio copy uses a fixed port offset of 100 and reads the guest password from the environment.
