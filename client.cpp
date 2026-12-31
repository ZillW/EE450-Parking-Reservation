#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <cstring>
#include <cstdlib>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>

using namespace std;

#define TARGET_IP "127.0.0.1"
#define PORT_OFFSET 100
#define TCP_PORT (25000 + PORT_OFFSET)
#define CHUNK_SIZE 4096

void *get_in_addr(struct sockaddr *sa)
{
    if (sa->sa_family == AF_INET) {
        return &(((struct sockaddr_in*)sa)->sin_addr);
    }
    return &(((struct sockaddr_in6*)sa)->sin6_addr);
}

int sendall(int s, char *buf, int *len)
{
    int total = 0; 
    int bytesleft = *len; 
    int n;

    while(total < *len) {
        n = send(s, buf+total, bytesleft, 0);
        if (n == -1) { break; }
        total += n;
        bytesleft -= n;
    }
    *len = total; 
    return n==-1?-1:0; 
}

int main(int count, char *args[]) {
    if (count != 3) {
        cerr << "usage: client username password" << endl;
        exit(EXIT_FAILURE);
    }

    string u_name = args[1];
    string pwd = args[2];

    int client_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (client_socket < 0) {
        perror("Socket creation error");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in server_info;
    memset(&server_info, 0, sizeof(server_info));
    server_info.sin_family = AF_INET;
    server_info.sin_port = htons(TCP_PORT);
    if (inet_pton(AF_INET, TARGET_IP, &server_info.sin_addr) <= 0) {
        perror("Invalid address");
        exit(EXIT_FAILURE);
    }

    if (connect(client_socket, (struct sockaddr *)&server_info, sizeof(server_info)) < 0) {
        perror("Connection failed");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in local_info;
    socklen_t addr_len = sizeof(local_info);
    getsockname(client_socket, (struct sockaddr *)&local_info, &addr_len);
    int dyn_port = ntohs(local_info.sin_port);

    cout << "Client is up and running." << endl;

    string login_req = "AUTH " + u_name + " " + pwd;
    int len = login_req.length();
    if (sendall(client_socket, (char*)login_req.c_str(), &len) == -1) {
        perror("sendall failed");
        exit(EXIT_FAILURE);
    }

    cout << u_name << " sent an authentication request to the main server." << endl;

    char buffer[CHUNK_SIZE];
    memset(buffer, 0, CHUNK_SIZE);
    int read_size = recv(client_socket, buffer, CHUNK_SIZE - 1, 0);
    if (read_size < 0) {
        perror("Receive error");
        exit(EXIT_FAILURE);
    }
    
    string server_reply(buffer);
    bool guest_flag = (u_name == "guest");

    if (server_reply.find("SUCCESS") != string::npos) {
        if (guest_flag) {
            cout << "You have been granted guest access." << endl;
        } else {
            cout << u_name << " received the authentication result. Authentication successful." << endl;
        }
    } else {
        cout << "Authentication failed: username or password is incorrect." << endl;
        close(client_socket);
        exit(EXIT_FAILURE);
    }

    while (true) {
        if (guest_flag) {
            cout << "Please enter the command: <search <parking lot>>, <<quit>" << endl;
        } else {
            cout << "Please enter the command: <search <parking lot>>, <reserve <space> <timeslots>>, <lookup>, <cancel <space> <timeslots>>, <quit>" << endl;
        }

        string cmd_line;
        if (!getline(cin, cmd_line) || cmd_line.empty()) continue;

        stringstream input_ss(cmd_line);
        string operation;
        input_ss >> operation;

        if (guest_flag && (operation == "reserve" || operation == "lookup" || operation == "cancel")) {
            cout << "Guests can only check availability. Please log in as a member for full command access." << endl;
            cout << "---Start a new request---" << endl;
            continue;
        }

        if (operation == "quit") {
            string quit_msg = "QUIT";
            int q_len = quit_msg.length();
            sendall(client_socket, (char*)quit_msg.c_str(), &q_len);
            break;
        }
        else if (operation == "search") {
            string lot_name;
            if (!(input_ss >> lot_name)) lot_name = "ALL";

            if (guest_flag) {
                cout << "Guest sent an availability request to the main server." << endl;
            } else {
                cout << u_name << " sent an availability request to the main server." << endl;
            }

            string req_str = "SEARCH " + lot_name;
            int s_len = req_str.length();
            sendall(client_socket, (char*)req_str.c_str(), &s_len);

            memset(buffer, 0, CHUNK_SIZE);
            if (recv(client_socket, buffer, CHUNK_SIZE - 1, 0) <= 0) break;
            
            string result_data(buffer);
            cout << "The client received the response from the main server using TCP over port " << dyn_port << "." << endl;

            if (result_data == "FAIL_INVALID") {
                cout << "Invalid parking lot name." << endl;
            }
            else if (result_data.empty() || result_data == "FAIL") {
                cout << "No available spaces in " << (lot_name == "ALL" ? "all lots" : lot_name) << "." << endl;
            } else {
                string token;
                stringstream res_ss(result_data);
                while (getline(res_ss, token, '|')) {
                    stringstream section(token);
                    string s_id;
                    section >> s_id;
                    cout << s_id << ": Time slot(s)";
                    string t;
                    while (section >> t) cout << " " << t;
                    cout << endl;
                }
            }
            cout << "---Start a new request---" << endl;
        }
        else if (operation == "reserve") {
            string spot;
            if (!(input_ss >> spot)) {
                cout << "Error: Space code and timeslot(s) are required. Please specify a space code and at least one timeslot." << endl;
                continue;
            }
            
            string req_str = "RESERVE " + spot;
            string slot_val;
            bool has_slots = false;
            while (input_ss >> slot_val) {
                req_str += " " + slot_val;
                has_slots = true;
            }

            if (!has_slots) {
                cout << "Error: Space code and timeslot(s) are required. Please specify a space code and at least one timeslot." << endl;
                continue;
            }

            cout << u_name << " sent a reservation request to the main server." << endl;
            int r_len = req_str.length();
            sendall(client_socket, (char*)req_str.c_str(), &r_len);

            memset(buffer, 0, CHUNK_SIZE);
            if (recv(client_socket, buffer, CHUNK_SIZE - 1, 0) <= 0) break;
            string res_data(buffer);

            if (res_data.substr(0, 7) == "PARTIAL") {
                stringstream p_ss(res_data);
                string temp, token;
                p_ss >> temp; 
                
                cout << "Time slot(s)";
                while (p_ss >> token) {
                    if (token == "|") break;
                    cout << " " << token; 
                }
                cout << " not available. Do you want to reserve the remaining slots? (Y/N): ";
                
                string user_choice;
                getline(cin, user_choice);
                int c_len = user_choice.length();
                sendall(client_socket, (char*)user_choice.c_str(), &c_len);

                memset(buffer, 0, CHUNK_SIZE);
                if (recv(client_socket, buffer, CHUNK_SIZE - 1, 0) <= 0) break;
                res_data = string(buffer);
            }

            cout << "The client received the response from the main server using TCP over port " << dyn_port << "." << endl;

            if (res_data.substr(0, 7) == "SUCCESS") {
                stringstream final_ss(res_data);
                string prefix, r_spot, val;
                final_ss >> prefix >> r_spot;
                
                vector<string> confirmed_slots;
                string total_cost;
                
                while (final_ss >> val) {
                    if (val == "PRICE") {
                        final_ss >> total_cost;
                        break;
                    }
                    confirmed_slots.push_back(val);
                }

                cout << "Reservation successful for " << r_spot << " at time slot(s)";
                for (const auto& s : confirmed_slots) cout << " " << s;
                cout << "." << endl;
                cout << "Total cost: $" << total_cost << endl;
            } else {
                cout << "Cancellation failed: You do not have reservations for the specified slots." << endl;
            }
            cout << "---Start a new request---" << endl;
        }
        else if (operation == "lookup") {
            cout << u_name << " sent a lookup request to the main server." << endl;
            string req_str = "LOOKUP";
            int l_len = req_str.length();
            sendall(client_socket, (char*)req_str.c_str(), &l_len);

            memset(buffer, 0, CHUNK_SIZE);
            if (recv(client_socket, buffer, CHUNK_SIZE - 1, 0) <= 0) break;
            string res_data(buffer);

            cout << "The client received the response from the main server using TCP over port " << dyn_port << "." << endl;

            if (res_data == "FAIL_NO_RES" || res_data.empty()) {
                cout << "You have no current reservations." << endl;
            } else {
                cout << "Your reservations:" << endl;
                stringstream l_ss(res_data);
                string entry;
                while (getline(l_ss, entry, '|')) {
                    stringstream entry_ss(entry);
                    string sid, slot;
                    entry_ss >> sid;
                    cout << sid << ": Time slot(s)";
                    while (entry_ss >> slot) cout << " " << slot;
                    cout << endl;
                }
            }
            cout << "---Start a new request---" << endl;
        }
        else if (operation == "cancel") {
            string spot;
            if (!(input_ss >> spot)) {
                cout << "Error: Space code and timeslot(s) are required. Please specify what to cancel." << endl;
                continue;
            }
            
            string req_str = "CANCEL " + spot;
            string slot_val;
            bool has_slots = false;
            while (input_ss >> slot_val) {
                req_str += " " + slot_val;
                has_slots = true;
            }

            if (!has_slots) {
                cout << "Error: Space code and timeslot(s) are required. Please specify what to cancel." << endl;
                continue;
            }

            cout << u_name << " sent a cancellation request to the main server." << endl;
            int ca_len = req_str.length();
            sendall(client_socket, (char*)req_str.c_str(), &ca_len);

            memset(buffer, 0, CHUNK_SIZE);
            if (recv(client_socket, buffer, CHUNK_SIZE - 1, 0) <= 0) break;
            string res_data(buffer);

            cout << "The client received the response from the main server using TCP over port " << dyn_port << "." << endl;

            if (res_data.substr(0, 7) == "SUCCESS") {
                stringstream c_ss(res_data);
                string prefix, r_spot, val;
                c_ss >> prefix >> r_spot;

                vector<string> canceled_slots;
                string refund_amt;

                while (c_ss >> val) {
                    if (val == "REFUND") {
                        c_ss >> refund_amt;
                        break;
                    }
                    canceled_slots.push_back(val);
                }

                cout << "Cancellation successful for " << r_spot << " at time slot(s)";
                for (const auto& s : canceled_slots) cout << " " << s;
                cout << "." << endl;
                cout << "Refund amount: $" << refund_amt << endl;
            } else {
                cout << "Cancellation failed: You do not have reservations for the specified slots." << endl;
            }
            cout << "---Start a new request---" << endl;
        }
    }

    close(client_socket);
    return 0;
}