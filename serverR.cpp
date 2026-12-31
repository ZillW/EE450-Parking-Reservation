#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <cstring>
#include <cstdlib>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

using namespace std;

#define HOST_ADDR "127.0.0.1"
#define PORT_OFFSET 100
#define MY_PORT (22000 + PORT_OFFSET)
#define BUF_SIZE 4096
#define DATA_FILE "spaces.txt"

map<string, vector<int>> lot_data;

void init_data() {
    ifstream fs(DATA_FILE);
    if (!fs) return;

    string line;
    while (getline(fs, line)) {
        if (line.empty()) continue;
        stringstream ss(line);
        string spot;
        ss >> spot;
        
        vector<int> time_slots(13, 0);
        int val;
        for(int i=1; i<=12; ++i) {
            if(ss >> val) {
                time_slots[i] = val;
            }
        }
        lot_data[spot] = time_slots;
    }
    fs.close();
}

string query_spots(const string& prefix) {
    string output = "";
    for (map<string, vector<int>>::iterator it = lot_data.begin(); it != lot_data.end(); ++it) {
        string s_id = it->first;
        vector<int>& t_slots = it->second;

        if (prefix != "ALL" && s_id.substr(0, 1) != prefix.substr(0, 1)) {
            continue;
        }
        
        string open_slots = "";
        for(int i=1; i<=12; ++i) {
            if (t_slots[i] == 0) {
                open_slots += to_string(i) + " ";
            }
        }

        if (!open_slots.empty()) {
            if (open_slots.length() > 0) open_slots.pop_back();
            output += s_id + " " + open_slots + "|";
        }
    }
    if (!output.empty()) output.pop_back(); 
    return output;
}

int main() {
    init_data();

    int sock_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock_fd < 0) {
        perror("Socket init failed");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in srv_addr;
    memset(&srv_addr, 0, sizeof(srv_addr));
    srv_addr.sin_family = AF_INET;
    srv_addr.sin_addr.s_addr = inet_addr(HOST_ADDR);
    srv_addr.sin_port = htons(MY_PORT);

    if (bind(sock_fd, (struct sockaddr *)&srv_addr, sizeof(srv_addr)) < 0) {
        perror("Bind failed");
        exit(EXIT_FAILURE);
    }

    cout << "Server R is up and running using UDP on port " << MY_PORT << "." << endl;

    char buffer[BUF_SIZE];
    struct sockaddr_in client_addr;
    socklen_t client_len = sizeof(client_addr);

    while (true) {
        memset(buffer, 0, BUF_SIZE);
        int recv_bytes = recvfrom(sock_fd, buffer, BUF_SIZE - 1, 0, (struct sockaddr *)&client_addr, &client_len);
        if (recv_bytes < 0) continue;

        buffer[recv_bytes] = '\0';
        stringstream ss(buffer);
        string op_code;
        ss >> op_code;

        string reply = "";

        if (op_code == "SEARCH") {
            cout << "Server R received an availability request from the main server." << endl;
            
            string p_lot;
            ss >> p_lot; 
            
            if (p_lot != "UPC" && p_lot != "HSC") {
                reply = "FAIL_INVALID";
            } else {
                reply = query_spots(p_lot);
                if (reply.empty()) {
                    reply = "FAIL";
                }
            }
            
            cout << "Server R finished sending the response to the main server." << endl;
        }
        else if (op_code == "RESERVE") {
            cout << "Server R received a reservation request from the main server." << endl;
            
            string u_name, spot_id;
            ss >> u_name >> spot_id;
            vector<int> req_list;
            int t;
            while(ss >> t) req_list.push_back(t);

            if (lot_data.find(spot_id) == lot_data.end()) {
                reply = "FAIL InvalidSpace";
            } else {
                vector<int> busy_slots;
                for(size_t i = 0; i < req_list.size(); ++i) {
                    int slot = req_list[i];
                    if (lot_data[spot_id][slot] != 0) {
                        busy_slots.push_back(slot);
                    }
                }

                if (busy_slots.empty()) {
                    for(size_t i = 0; i < req_list.size(); ++i) {
                        lot_data[spot_id][req_list[i]] = 999;
                    }

                    reply = "SUCCESS " + spot_id;
                    cout << "All requested time slots are available." << endl;
                    cout << "Successfully reserved " << spot_id << " at time slot(s)";
                    for(size_t i = 0; i < req_list.size(); ++i) {
                        reply += " " + to_string(req_list[i]);
                        cout << " " << req_list[i];
                    }
                    cout << " for " << u_name << "." << endl;

                } else if (busy_slots.size() == req_list.size()) {
                    cout << "Time slot(s)";
                    for(size_t i = 0; i < busy_slots.size(); ++i) cout << " " << busy_slots[i];
                    cout << " not available for " << spot_id << "." << endl;
                    reply = "FAIL"; 
                } else {
                    cout << "Time slot(s)";
                    reply = "PARTIAL";
                    for(size_t i = 0; i < busy_slots.size(); ++i) {
                        cout << " " << busy_slots[i];
                        reply += " " + to_string(busy_slots[i]);
                    }
                    cout << " not available for " << spot_id << ". Requesting to reserve rest available slots (Y/N)." << endl;
                    
                    reply += " |";

                    for(size_t i = 0; i < req_list.size(); ++i) {
                        bool is_clash = false;
                        for(size_t j = 0; j < busy_slots.size(); ++j) {
                            if(busy_slots[j] == req_list[i]) is_clash = true;
                        }
                        if(!is_clash) reply += " " + to_string(req_list[i]);
                    }
                }
            }
        }
        else if (op_code == "RESERVE_COMMIT") {
            string u_name, spot_id;
            ss >> u_name >> spot_id;
            vector<int> final_list;
            int t;
            while(ss >> t) final_list.push_back(t);

            cout << "User confirmed partial reservation." << endl;

            for(size_t i = 0; i < final_list.size(); ++i) {
                lot_data[spot_id][final_list[i]] = 999; 
            }

            reply = "SUCCESS " + spot_id;
            cout << "Successfully reserved " << spot_id << " at time slot(s)";
            for(size_t i = 0; i < final_list.size(); ++i) {
                reply += " " + to_string(final_list[i]);
                cout << " " << final_list[i];
            }
            cout << " for " << u_name << "." << endl;
        }
        else if (op_code == "RESERVE_CANCEL") {
             cout << "Reservation cancelled." << endl;
             reply = "FAIL Cancelled";
        }
        else if (op_code == "LOOKUP") {
            cout << "Server R received a lookup request from the main server." << endl;
            string u_name;
            ss >> u_name;
            
            string found_str = "";
            for (map<string, vector<int>>::iterator it = lot_data.begin(); it != lot_data.end(); ++it) {
                string s_id = it->first;
                vector<int>& t_slots = it->second;

                string my_times = "";
                for(int i=1; i<=12; ++i) {
                    if (t_slots[i] == 999) { 
                        my_times += to_string(i) + " ";
                    }
                }
                if (!my_times.empty()) {
                    if(my_times.length() > 0) my_times.pop_back();
                    found_str += s_id + " " + my_times + "|";
                }
            }
            if(!found_str.empty()) found_str.pop_back();
            reply = found_str;
            
            if (reply.empty()) {
                reply = "FAIL_NO_RES";
            }
            
            cout << "Server R finished sending the reservation information to the main server." << endl;
        }
        else if (op_code == "CANCEL") {
            cout << "Server R received a cancellation request from the main server." << endl;
            string u_name, spot_id;
            ss >> u_name >> spot_id;
            vector<int> c_list;
            int t;
            while(ss >> t) c_list.push_back(t);

            bool can_cancel = true;
            if (lot_data.find(spot_id) == lot_data.end()) can_cancel = false;
            else {
                for(size_t i = 0; i < c_list.size(); ++i) {
                    int slot = c_list[i];
                    if (lot_data[spot_id][slot] != 999 && lot_data[spot_id][slot] != 12) { 
                        can_cancel = false;
                    }
                }
            }

            if (can_cancel) {
                for(size_t i = 0; i < c_list.size(); ++i) {
                    lot_data[spot_id][c_list[i]] = 0;
                }
                reply = "SUCCESS " + spot_id;
                cout << "Successfully cancelled reservation for " << spot_id << " at time slot(s)";
                for(size_t i = 0; i < c_list.size(); ++i) {
                    cout << " " << c_list[i];
                    reply += " " + to_string(c_list[i]);
                }
                cout << " for " << u_name << "." << endl;
            } else {
                cout << "No reservation found for " << u_name << " at " << spot_id << " time slot(s)";
                for(size_t i = 0; i < c_list.size(); ++i) cout << " " << c_list[i];
                cout << "." << endl;
                reply = "FAIL";
            }
        }

        if (sendto(sock_fd, reply.c_str(), reply.length(), 0, (struct sockaddr *)&client_addr, client_len) < 0) {
            perror("Sendto failed");
        }
    }

    close(sock_fd);
    return 0;
}