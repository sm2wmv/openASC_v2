#include "generic.h"
#include <QRegularExpression>
#include <QStringList>
#include "commclass.h"

char strIsValidOutputStr(QString str) {
	for (int i=0;i<str.length();i++) {
		//Check if the output string contains any invalid characters
		if (((str[i] < '0') || (str[i] > '9')) && (str[i] != ' ') && (str[i] != '@') && (str[i] != ','))
			return(0);
	}
	
	return(1);
}



bool parseOutputRoute(const QString &text, QByteArray &bytes, int capacity) {
    bytes.clear();
    if(text.trimmed().isEmpty()) return true;
    const auto groups=text.trimmed().split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);
    for(const auto &group:groups) {
        const auto parts=group.split('@');
        if(parts.size()!=2 || !strIsNumeric(parts[1])) return false;
        bool ok; const uint address=parts[1].toUInt(&ok);
        if(!ok || address>254) return false;
        const auto outputs=parts[0].split(',');
        if(outputs.isEmpty() || outputs.size()>15) return false;
        for(const auto &item:outputs) {
            if(!strIsNumeric(item)) return false;
            const uint value=item.toUInt(&ok);
            if(!ok || !value || value>254 || (!address && value>12)) return false;
            bytes.append(char(value));
        }
        bytes.append(char(255)); bytes.append(char(address));
        if(bytes.size()>capacity) return false;
    }
    return true;
}
QByteArray strConvertToOutputStr(QString text) {
    QByteArray result;
    if(!parseOutputRoute(text,result)) result.clear();
    return result;
}
QString outputRouteText(const QByteArray &bytes,bool *ok) {
    QStringList groups,outputs;
    bool valid=true;
    for(int i=0;i<bytes.size();++i) {
        const auto value=quint8(bytes[i]);
        if(value!=255) {
            if(!value) { valid=false; break; }
            outputs.append(QString::number(value));
        } else {
            if(outputs.isEmpty() || ++i>=bytes.size()) { valid=false; break; }
            groups.append(outputs.join(',')+'@'+QString::number(quint8(bytes[i])));
            outputs.clear();
        }
    }
    QByteArray checked;
    const auto text=groups.join(' ');
    valid=valid && outputs.isEmpty() && parseOutputRoute(text,checked,bytes.size()) && checked==bytes;
    if(ok) *ok=valid;
    return valid ? text : QString();
}

char strIsNumeric(QString str) {	
	if (str == "")
		return(0);	
	
	for (int i=0;i<str.length();i++) {
		if ((str[i] < '0') || (str[i] > '9'))
			return(0);
	}

	return(1);
}
