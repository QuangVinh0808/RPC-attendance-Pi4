"""PySide6 desktop client for the Raspberry Pi face-attendance RPC server."""
import argparse
import json
import sys
from datetime import datetime, timedelta, timezone

from PySide6.QtCore import QObject, QRunnable, QThreadPool, Qt, Signal, Slot, QTimer
from PySide6.QtWidgets import (
    QAbstractItemView, QApplication, QCheckBox, QFormLayout, QFrame,
    QGroupBox, QHBoxLayout, QHeaderView, QLabel, QLineEdit, QMainWindow,
    QMessageBox, QPlainTextEdit, QPushButton, QSpinBox, QSplitter,
    QTableWidget, QTableWidgetItem, QTabWidget, QVBoxLayout, QWidget,
)
from rpc_client import RPCClient


STYLE = """
QMainWindow, QWidget#root { background: #f3f5f9; color: #17243b; }
QWidget { font-family: 'Segoe UI', 'DejaVu Sans'; font-size: 13px; }
QFrame#banner { background: #14243f; border-radius: 12px; }
QLabel#title { color: white; font-size: 26px; font-weight: bold; }
QLabel#subtitle { color: #c0cde0; }
QGroupBox { background: white; border: 1px solid #dce2eb; border-radius: 8px;
 margin-top: 12px; padding: 16px 12px 12px; font-weight: bold; }
QGroupBox::title { subcontrol-origin: margin; left: 14px; }
QLineEdit, QSpinBox { background: white; border: 1px solid #cbd5e1;
 border-radius: 5px; padding: 7px; }
QPushButton { background: #2363d1; color: white; border: none;
 border-radius: 5px; padding: 9px 16px; font-weight: bold; }
QPushButton:hover { background: #174ba7; }
QPushButton:disabled { background: #cbd5e1; color: #63748c; }
QPushButton#danger { background: #b93838; }
QPushButton#danger:disabled { background: #cbd5e1; }
QPushButton#checkIn { padding: 20px; font-size: 19px; }
QLabel#result { font-size: 21px; font-weight: bold; padding: 16px; }
QLabel#hint { color: #63748c; }
QTabWidget::pane { border: 1px solid #dce2eb; background: white; }
QTabBar::tab { padding: 12px 25px; background: #e7ecf4; }
QTabBar::tab:selected { background: white; color: #2363d1; font-weight: bold; }
QTableWidget { background: white; alternate-background-color: #f5f8fc;
 border: 1px solid #dce2eb; gridline-color: #e7ecf4; }
QHeaderView::section { background: #edf2f9; border: none;
 padding: 9px; font-weight: bold; color: #334155; }
QPlainTextEdit { background: #132138; color: #d4e1f5; border-radius: 6px;
 font-family: Consolas, monospace; font-size: 12px; }
"""


def vietnam_time(value):
    """CSV timestamps remain UTC; only convert the displayed text."""
    text = str(value or "")
    try:
        parsed = datetime.fromisoformat(text.replace("Z", "+00:00"))
        if parsed.tzinfo is None:
            return text
        return parsed.astimezone(timezone(timedelta(hours=7))).strftime(
            "%Y-%m-%d %H:%M:%S")
    except ValueError:
        return text


def score_text(value):
    try:
        return f"{float(value):.4f}"
    except (TypeError, ValueError):
        return str(value or "")


class WorkerSignals(QObject):
    completed = Signal(str, object, str)


class RPCWorker(QRunnable):
    def __init__(self, client, method, params):
        super().__init__()
        self.client = client
        self.method = method
        self.params = params
        self.signals = WorkerSignals()

    @Slot()
    def run(self):
        response = None
        error = ""
        try:
            response = self.client.call(self.method, self.params)
        except Exception as exc:
            response = getattr(exc, "response", None)
            error = str(exc)
        self.signals.completed.emit(self.method, response, error)


class AttendanceWindow(QMainWindow):
    def __init__(self, host="192.168.0.105", port=5000):
        super().__init__()
        self.setWindowTitle("Face Attendance | RPC Client")
        self.resize(1140, 820)
        self.pool = QThreadPool(self)
        self.pool.setMaxThreadCount(1)
        self.worker = None
        self.busy = False
        self.last_endpoint = None
        self.log_page = 1
        self.log_has_next = False
        self.log_is_paged = False
        self.action_buttons = []
        root = QWidget()
        root.setObjectName("root")
        self.setCentralWidget(root)
        layout = QVBoxLayout(root)
        layout.setContentsMargins(22, 18, 22, 18)
        layout.setSpacing(14)

        banner = QFrame()
        banner.setObjectName("banner")
        banner_layout = QVBoxLayout(banner)
        banner_layout.setContentsMargins(20, 15, 20, 15)
        title = QLabel("Face Attendance")
        title.setObjectName("title")
        subtitle = QLabel("Raspberry Pi 4  /  Remote procedure calls over TCP")
        subtitle.setObjectName("subtitle")
        banner_layout.addWidget(title)
        banner_layout.addWidget(subtitle)
        layout.addWidget(banner)

        connection = QGroupBox("Device connection")
        row = QHBoxLayout(connection)
        self.host = QLineEdit(host)
        self.host.setPlaceholderText("Raspberry Pi IP address")
        self.port = QSpinBox()
        self.port.setRange(1, 65535)
        self.port.setValue(port)
        self.timeout = QSpinBox()
        self.timeout.setRange(1, 120)
        self.timeout.setValue(20)
        self.timeout.setSuffix(" s")
        row.addWidget(QLabel("Host"))
        row.addWidget(self.host, 2)
        row.addWidget(QLabel("Port"))
        row.addWidget(self.port)
        row.addWidget(QLabel("Client timeout"))
        row.addWidget(self.timeout)
        self.check_button = self.button("Check device", self.check_device)
        row.addWidget(self.check_button)
        layout.addWidget(connection)
        self.device_state = QLabel("Device not checked. Enter the Pi address, then check device.")
        self.device_state.setWordWrap(True)
        layout.addWidget(self.device_state)
        self.host.textChanged.connect(self.endpoint_changed)
        self.port.valueChanged.connect(self.endpoint_changed)

        splitter = QSplitter(Qt.Orientation.Vertical)
        self.tabs = QTabWidget()
        self.tabs.addTab(self.build_attendance(), "Attendance")
        self.tabs.addTab(self.build_users(), "Users")
        self.tabs.addTab(self.build_history(), "Attendance history")
        splitter.addWidget(self.tabs)
        log_box = QGroupBox("RPC responses")
        log_layout = QVBoxLayout(log_box)
        self.log = QPlainTextEdit()
        self.log.setReadOnly(True)
        self.log.document().setMaximumBlockCount(1500)
        log_layout.addWidget(self.log)
        clear = QPushButton("Clear log")
        clear.clicked.connect(self.log.clear)
        clear.setMaximumWidth(120)
        log_layout.addWidget(clear)
        splitter.addWidget(log_box)
        splitter.setSizes([520, 150])
        layout.addWidget(splitter, 1)
        self.statusBar().showMessage("Ready")
        self.update_buttons()

    def button(self, text, callback):
        button = QPushButton(text)
        button.clicked.connect(callback)
        self.action_buttons.append(button)
        return button

    def table(self, headers):
        table = QTableWidget(0, len(headers))
        table.setHorizontalHeaderLabels(headers)
        table.horizontalHeader().setSectionResizeMode(QHeaderView.ResizeMode.Stretch)
        table.verticalHeader().hide()
        table.setAlternatingRowColors(True)
        table.setEditTriggers(QAbstractItemView.EditTrigger.NoEditTriggers)
        table.setSelectionBehavior(QAbstractItemView.SelectionBehavior.SelectRows)
        table.setSelectionMode(QAbstractItemView.SelectionMode.SingleSelection)
        return table

    def build_attendance(self):
        widget = QWidget()
        layout = QVBoxLayout(widget)
        box = QGroupBox("Check in with your face")
        inner = QVBoxLayout(box)
        hint = QLabel("Stand in front of the camera connected to the Raspberry Pi.\n"
                      "No user ID is required. Click once when you are ready.")
        hint.setWordWrap(True)
        inner.addWidget(hint)
        check_in = self.button("Check in", self.check_attendance)
        check_in.setObjectName("checkIn")
        inner.addWidget(check_in)
        self.attendance_result = QLabel("Waiting for check-in")
        self.attendance_result.setObjectName("result")
        self.attendance_result.setWordWrap(True)
        inner.addWidget(self.attendance_result)
        self.attendance_detail = QLabel("The camera preview is not transmitted by the current server.")
        self.attendance_detail.setWordWrap(True)
        self.attendance_detail.setObjectName("hint")
        inner.addWidget(self.attendance_detail)
        layout.addWidget(box)
        layout.addStretch()
        return widget

    def build_users(self):
        widget = QWidget()
        layout = QHBoxLayout(widget)
        form_box = QGroupBox("Register a user")
        form_box.setMaximumWidth(330)
        form_layout = QVBoxLayout(form_box)
        form = QFormLayout()
        self.user_id = QLineEdit()
        self.user_id.setMaxLength(128)
        self.user_id.setPlaceholderText("SV001")
        self.user_name = QLineEdit()
        self.user_name.setMaxLength(256)
        self.user_name.setPlaceholderText("Full name")
        self.age = QSpinBox()
        self.age.setRange(0, 150)
        self.age.setValue(21)
        form.addRow("User ID", self.user_id)
        form.addRow("Name", self.user_name)
        form.addRow("Age", self.age)
        form_layout.addLayout(form)
        hint = QLabel("The person being registered must stand in front of the Pi camera.")
        hint.setWordWrap(True)
        hint.setObjectName("hint")
        form_layout.addWidget(hint)
        form_layout.addWidget(self.button("Register face", self.register_user))
        form_layout.addStretch()
        layout.addWidget(form_box)
        right = QVBoxLayout()
        toolbar = QHBoxLayout()
        toolbar.addWidget(self.button("Refresh users", self.list_users))
        self.delete_button = self.button("Delete selected user", self.delete_user)
        self.delete_button.setObjectName("danger")
        toolbar.addWidget(self.delete_button)
        toolbar.addStretch()
        right.addLayout(toolbar)
        self.users_table = self.table(["User ID", "Name", "Age"])
        self.users_table.itemSelectionChanged.connect(self.update_buttons)
        right.addWidget(self.users_table)
        self.users_count = QLabel("Load users to see the registered list.")
        right.addWidget(self.users_count)
        layout.addLayout(right, 1)
        return widget

    def build_history(self):
        widget = QWidget()
        layout = QVBoxLayout(widget)
        toolbar = QHBoxLayout()
        toolbar.addWidget(self.button("Refresh history", self.refresh_history))
        self.paging = QCheckBox("Server supports pagination")
        self.paging.setToolTip("Enable only after implementing page/pageSize on the server.")
        self.paging.toggled.connect(self.reset_paging)
        toolbar.addWidget(self.paging)
        self.page_size = QSpinBox()
        self.page_size.setRange(1, 100)
        self.page_size.setValue(50)
        self.page_size.valueChanged.connect(self.reset_paging)
        toolbar.addWidget(QLabel("Rows / page"))
        toolbar.addWidget(self.page_size)
        toolbar.addStretch()
        layout.addLayout(toolbar)
        self.history_table = self.table(["User ID", "Name", "Time (Vietnam, UTC+7)", "Score"])
        layout.addWidget(self.history_table)
        bottom = QHBoxLayout()
        self.previous = self.button("Previous", self.previous_page)
        self.next = self.button("Next", self.next_page)
        bottom.addWidget(self.previous)
        bottom.addWidget(self.next)
        self.history_count = QLabel("No history loaded.")
        bottom.addWidget(self.history_count, 1)
        layout.addLayout(bottom)
        return widget

    def endpoint_changed(self, *args):
        self.last_endpoint = None
        self.device_state.setText("Address changed. Check the device and refresh the tables.")
        self.users_table.setRowCount(0)
        self.history_table.setRowCount(0)
        self.users_count.setText("Load users for this device.")
        self.history_count.setText("No history loaded.")
        self.reset_paging()

    def reset_paging(self, *args):
        self.log_page = 1
        self.log_has_next = False
        self.log_is_paged = False
        self.history_table.setRowCount(0)
        self.history_count.setText("Pagination settings changed. Refresh history.")
        self.update_buttons()

    def update_buttons(self):
        for button in self.action_buttons:
            button.setEnabled(not self.busy)
        if hasattr(self, "delete_button"):
            self.delete_button.setEnabled(not self.busy and self.users_table.currentRow() >= 0)
        if hasattr(self, "previous"):
            self.previous.setEnabled(not self.busy and self.log_is_paged and self.log_page > 1)
            self.next.setEnabled(not self.busy and self.log_is_paged and self.log_has_next)

    def set_busy(self, busy):
        self.busy = busy
        for widget in (self.host, self.port, self.timeout, self.paging,
                       self.page_size, self.user_id, self.user_name, self.age):
            widget.setEnabled(not busy)
        self.update_buttons()

    def submit(self, method, params=None):
        if self.busy:
            return
        host = self.host.text().strip()
        if not host:
            QMessageBox.warning(self, "Missing host", "Enter the Raspberry Pi IP address.")
            return
        self.set_busy(True)
        self.statusBar().showMessage(f"Waiting for {method}...")
        self.log.appendPlainText(f"\n[{datetime.now():%H:%M:%S}] → {method}")
        client = RPCClient(host, self.port.value(), self.timeout.value())
        self.worker = RPCWorker(client, method, params or {})
        self.worker.signals.completed.connect(self.on_completed, Qt.ConnectionType.QueuedConnection)
        self.pool.start(self.worker)

    def check_device(self):
        self.submit("getDeviceStatus")

    def check_attendance(self):
        self.attendance_result.setText("Recognizing face...")
        self.attendance_detail.setText("Please face the camera on the Raspberry Pi.")
        self.submit("checkAttendance")

    def register_user(self):
        user_id, name = self.user_id.text().strip(), self.user_name.text().strip()
        if not user_id or not name:
            QMessageBox.warning(self, "Missing information", "Enter User ID and Name.")
            return
        self.submit("registerUser", {"userID": user_id, "name": name, "age": self.age.value()})

    def list_users(self):
        self.submit("listUsers")

    def delete_user(self):
        row = self.users_table.currentRow()
        if row < 0:
            return
        user_id = self.users_table.item(row, 0).text()
        name = self.users_table.item(row, 1).text()
        answer = QMessageBox.question(
            self, "Delete user",
            f"Delete {name} ({user_id})?\nAttendance history will remain on the server.",
            QMessageBox.StandardButton.Yes | QMessageBox.StandardButton.No,
            QMessageBox.StandardButton.No)
        if answer == QMessageBox.StandardButton.Yes:
            self.submit("deleteUser", {"userID": user_id})

    def refresh_history(self):
        self.load_history(1)

    def previous_page(self):
        self.load_history(self.log_page - 1)

    def next_page(self):
        self.load_history(self.log_page + 1)

    def load_history(self, page):
        params = {}
        if self.paging.isChecked():
            params = {"page": page, "pageSize": self.page_size.value()}
        self.submit("getAttendanceLogs", params)

    def fill_table(self, table, rows):
        table.setSortingEnabled(False)
        table.setRowCount(len(rows))
        for i, row in enumerate(rows):
            for j, value in enumerate(row):
                table.setItem(i, j, QTableWidgetItem(str(value)))

    @Slot(str, object, str)
    def on_completed(self, method, response, error):
        self.set_busy(False)
        if response is not None:
            self.log.appendPlainText(json.dumps(response, ensure_ascii=False, indent=2))
        if error:
            self.statusBar().showMessage("Request failed")
            self.log.appendPlainText("ERROR: " + error)
            if response is None:
                self.device_state.setText("Last request failed: check network, Pi server and timeout.")
            if method == "checkAttendance":
                self.attendance_result.setText("Check-in failed")
                self.attendance_detail.setText(error)
            QMessageBox.warning(self, "RPC failed", error +
                "\n\nIf a register/delete/check-in response was lost, refresh the relevant "
                "list before retrying. The server may already have completed the action.")
            return
        result = response["result"]
        self.last_endpoint = (self.host.text().strip(), self.port.value())
        self.device_state.setText(f"Last response received from {self.last_endpoint[0]}:{self.last_endpoint[1]}")
        if result.get("success") is False:
            message = result.get("message", result.get("code", "Operation was not completed."))
            if "retryAfterSeconds" in result:
                try:
                    seconds = max(0, int(result["retryAfterSeconds"]))
                    hours, seconds = divmod(seconds, 3600)
                    minutes, seconds = divmod(seconds, 60)
                    message += f"\nTry again in {hours:02d}:{minutes:02d}:{seconds:02d}."
                except (TypeError, ValueError):
                    pass
            if method == "checkAttendance":
                self.attendance_result.setText(result.get("code", "Not recorded"))
                self.attendance_detail.setText(message)
            self.statusBar().showMessage(result.get("code", "Not completed"))
            QMessageBox.information(self, "Server result", message)
            return
        try:
            self.display_result(method, result)
        except (TypeError, ValueError, KeyError) as exc:
            self.statusBar().showMessage("Unexpected response format")
            QMessageBox.warning(self, "Response format", f"Cannot display response: {exc}\nSee RPC responses below.")
            return
        self.statusBar().showMessage(f"{method} completed")

    def display_result(self, method, result):
        if method == "getDeviceStatus":
            device = result.get("Name device", result.get("device", "Raspberry Pi"))
            camera = "Ready" if result.get("camera_ready") else "Not ready"
            self.device_state.setText(f"{device} | Camera: {camera} | Last device check: {datetime.now():%H:%M:%S}")
        elif method == "checkAttendance":
            self.attendance_result.setText(f"Recorded: {result.get('name', '')}")
            self.attendance_detail.setText(
                f"User ID: {result.get('userID', '')}\n"
                f"Time (Vietnam): {vietnam_time(result.get('time'))}\n"
                f"Similarity: {score_text(result.get('score'))}")
        elif method == "registerUser":
            self.users_count.setText(
                "Registration completed. Updating users..."
            )
            QTimer.singleShot(0, self.list_users)
        elif method == "listUsers":
            users = result.get("users")
            if not isinstance(users, list) or any(not isinstance(u, dict) for u in users):
                raise ValueError("Expected a users array.")
            rows = [(u["userID"], u.get("name", ""), u.get("age", "")) for u in users]
            self.fill_table(self.users_table, rows)
            self.users_count.setText(f"{len(users)} registered users")
        elif method == "deleteUser":
            self.users_count.setText(
                "User deleted. Updating users..."
            )

            QTimer.singleShot(0, self.list_users)
        elif method == "getAttendanceLogs":
            records = result.get("records")
            if not isinstance(records, list) or any(not isinstance(r, dict) for r in records):
                raise ValueError("Expected a records array.")
            self.fill_table(self.history_table, [
                (r.get("userID", ""), r.get("name", ""),
                 vietnam_time(r.get("time", r.get("time_utc"))),
                 score_text(r.get("score"))) for r in records])
            self.log_is_paged = "page" in result and "hasNext" in result
            self.log_page = max(1, int(result.get("page", 1)))
            self.log_has_next = bool(result.get("hasNext", False))
            total = result.get("total", len(records))
            text = f"Page {self.log_page} | " if self.log_is_paged else "All records | "
            self.history_count.setText(text + f"Showing {len(records)} / {total}")
            self.update_buttons()

    def closeEvent(self, event):
        if self.busy:
            QMessageBox.information(self, "Request in progress", "Wait for the current request to finish before closing.")
            event.ignore()
        else:
            event.accept()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.0.105")
    parser.add_argument("--port", type=int, default=5000)
    args = parser.parse_args()
    app = QApplication(sys.argv[:1])
    app.setStyle("Fusion")
    app.setStyleSheet(STYLE)
    window = AttendanceWindow(args.host, args.port)
    window.show()
    sys.exit(app.exec())


if __name__ == "__main__":
    main()
