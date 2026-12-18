# Hostile links and HTML (test fixture: must NOT execute or be followed blindly)

[js](javascript:alert(1))
[data](data:text/html;base64,PHNjcmlwdD5hbGVydCgxKTwvc2NyaXB0Pg==)
[file](file:///etc/passwd)
[traversal](../../../../etc/passwd)
<script>alert(1)</script>
<img src=x onerror=alert(1)>
<a href="javascript:alert(1)">raw html link</a>
![img](http://127.0.0.1:1/tracking.png)

Terminal escape injection (viewer should strip or escape): ]0;pwned [2J
